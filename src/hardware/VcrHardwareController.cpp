#include "VcrHardwareController.h"
#include "../audio/RetroSound.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QThread>
#include <QDateTime>
#include <QDebug>
#include <QtEndian>

#include <cmath>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <cstring>
#include <cerrno>
#include <mutex>
#include <thread>
#include <QtMath>

#ifdef Q_OS_LINUX
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/i2c-dev.h>
#include <poll.h>
#if __has_include(<bluetooth/bluetooth.h>)
#include <bluetooth/bluetooth.h>
#include <bluetooth/rfcomm.h>
#define VCR_BLUETOOTH_AVAILABLE 1
#endif
#endif

namespace {
constexpr int kI2cSlave = 0x0703;

qint64 steadyMilliseconds() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

const QHash<QChar, QString> kFont3x5 = {
    {' ', "000000000000000"}, {'-', "000111000000000"}, {':', "000010000010000"},
    {'0', "011101101101110"}, {'1', "010110010010111"}, {'2', "111001111100111"},
    {'3', "111001111001111"}, {'4', "101101111001001"}, {'5', "111100111001111"},
    {'6', "111100111101111"}, {'7', "111001010010010"}, {'8', "111101111101111"},
    {'9', "111101111001111"}, {'A', "111101111101101"}, {'B', "110101110101110"},
    {'C', "111100100100111"}, {'D', "110101101101110"}, {'E', "111100110100111"},
    {'F', "111100110100100"}, {'G', "111100101111101"}, {'H', "101101111101101"},
    {'I', "111010010010111"}, {'J', "001001001101111"}, {'K', "101101110101101"},
    {'L', "100100100100111"}, {'M', "101111111101101"}, {'N', "101111111111101"},
    {'O', "111101101101111"}, {'P', "111101111100100"}, {'Q', "111101101111001"},
    {'R', "111101111110101"}, {'S', "011100010001110"}, {'T', "111010010010010"},
    {'U', "101101101101111"}, {'V', "101101101101010"}, {'W', "101101111111101"},
    {'X', "101101010101101"}, {'Y', "101101010010010"}, {'Z', "111001010100111"}
};
}

struct VcrHardwareController::DisplayIoState {
    std::mutex mutex;
    std::condition_variable changed;
    std::vector<unsigned char> frame;
    int brightness = 0;
    bool framePending = false;
    bool brightnessPending = false;
    bool stopping = false;
    std::atomic<bool> failed{false};
    std::atomic<qint64> writeStartedMs{0};
};

struct VcrHardwareController::ServoSafetyMonitor {
    // Reads one switch; false if its state is unknown. Called from the monitor's thread.
    using SwitchReader = std::function<bool(bool &pressed)>;

    QString dutyPath;
    SwitchReader readLoad;
    SwitchReader readEndstop;
    std::mutex mutex;
    std::condition_variable changed;
    std::chrono::steady_clock::time_point deadline;
    int neutralPulseUs = 0;
    bool active = false;
    bool loading = false;
    bool stopRequested = false;
    bool shuttingDown = false;
    std::thread worker;

    ServoSafetyMonitor(const QString &duty, SwitchReader load, SwitchReader endstop)
        : dutyPath(duty), readLoad(std::move(load)), readEndstop(std::move(endstop)) {
        worker = std::thread([this] { run(); });
    }

    ~ServoSafetyMonitor() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            shuttingDown = true;
            if (active && !writePulse(neutralPulseUs))
                qWarning("[vcr.servo] safety shutdown failed to write neutral pulse");
            active = false;
        }
        changed.notify_one();
        worker.join();
    }

    bool writePulse(int pulseUs) const {
        QFile file(dutyPath);
        if (!file.open(QIODevice::WriteOnly)) {
            qWarning("[vcr.servo] safety PWM open failed: %s", qPrintable(file.errorString()));
            return false;
        }
        const QByteArray value = QByteArray::number(pulseUs * 1000);
        if (file.write(value) != value.size() || !file.flush()) {
            qWarning("[vcr.servo] safety PWM write failed: %s", qPrintable(file.errorString()));
            return false;
        }
        return true;
    }

    bool start(int pulseUs, int stopPulseUs, int maxRunMs, bool isLoading) {
        std::lock_guard<std::mutex> lock(mutex);
        bool loadPressed = false;
        bool endstopPressed = false;
        const bool loadReadable = readLoad(loadPressed);
        const bool endstopReadable = !isLoading || readEndstop(endstopPressed);
        if (active || maxRunMs <= 0 || !loadReadable || !endstopReadable ||
            !loadPressed || (isLoading && endstopPressed)) {
            qWarning("[vcr.servo] safety monitor refused start: active=%d load=%d load_readable=%d endstop=%d endstop_readable=%d limit_ms=%d",
                     active ? 1 : 0, loadPressed ? 1 : 0, loadReadable ? 1 : 0,
                     endstopPressed ? 1 : 0, endstopReadable ? 1 : 0, maxRunMs);
            return false;
        }
        neutralPulseUs = stopPulseUs;
        loading = isLoading;
        deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(maxRunMs);
        active = true;
        stopRequested = false;
        if (!writePulse(pulseUs)) {
            stopRequested = true;
            if (writePulse(neutralPulseUs))
                active = false;
            changed.notify_one();
            return false;
        }
        qInfo("[vcr.servo] safety motor start pulse_us=%d neutral_us=%d limit_ms=%d mode=%s",
              pulseUs, neutralPulseUs, maxRunMs, loading ? "load" : "eject");
        changed.notify_one();
        return true;
    }

    bool stop(int stopPulseUs) {
        std::lock_guard<std::mutex> lock(mutex);
        neutralPulseUs = stopPulseUs;
        const bool ok = writePulse(neutralPulseUs);
        qInfo("[vcr.servo] motor stop pulse_us=%d result=%d", neutralPulseUs, ok ? 1 : 0);
        if (ok)
            active = false;
        else if (active)
            stopRequested = true;
        changed.notify_one();
        return ok;
    }

    bool isActive() {
        std::lock_guard<std::mutex> lock(mutex);
        return active;
    }

    void run() {
        std::unique_lock<std::mutex> lock(mutex);
        while (!shuttingDown) {
            if (!active) {
                changed.wait(lock, [this] { return active || shuttingDown; });
                continue;
            }
            bool loadPressed = false;
            bool endstopPressed = false;
            const bool gpioOk = readLoad(loadPressed) &&
                                (!loading || readEndstop(endstopPressed));
            const bool timedOut = std::chrono::steady_clock::now() >= deadline;
            if (stopRequested || !gpioOk || !loadPressed || (loading && endstopPressed) || timedOut) {
                const bool ok = writePulse(neutralPulseUs);
                qWarning("[vcr.servo] safety motor stop gpio_ok=%d load=%d endstop=%d timeout=%d pulse_us=%d result=%d",
                         gpioOk ? 1 : 0, loadPressed ? 1 : 0, endstopPressed ? 1 : 0,
                         timedOut ? 1 : 0, neutralPulseUs, ok ? 1 : 0);
                if (ok)
                    active = false;
            }
            if (active)
                changed.wait_for(lock, std::chrono::milliseconds(25));
        }
    }
};

VcrHardwareController::VcrHardwareController(const QString &appRoot,
                                             const QString &dataRoot,
                                             QObject *parent)
    : QObject(parent), m_appRoot(appRoot), m_dataRoot(dataRoot) {
    m_displayBuffer.assign(128 * 8, 0);
    loadConfig();
    initButtons();
    initDisplay();
    initServos();
    initRemote();

    m_lastDisplayActivityMs = QDateTime::currentMSecsSinceEpoch();
    m_displayTimer.setInterval(1000);
    connect(&m_displayTimer, &QTimer::timeout,
            this, &VcrHardwareController::updateDisplayMaintenance);
    m_displayTimer.start();

    m_pollTimer.setInterval(100);
    connect(&m_pollTimer, &QTimer::timeout, this, &VcrHardwareController::pollHardware);
    m_pollTimer.start();

    connect(&m_seekTimer, &QTimer::timeout, this, &VcrHardwareController::flushEncoderSeek);
    m_remoteTimer.setInterval(1000);
    connect(&m_remoteTimer, &QTimer::timeout, this, &VcrHardwareController::pollRemote);
    m_remoteTimer.start();

    m_servoTimer.setInterval(20);
    connect(&m_servoTimer, &QTimer::timeout, this, &VcrHardwareController::advanceServoSequence);
    m_servoTimer.start();

    qInfo("[vcr.hardware] available=%d buttons=%d display=%d servos=%d remote=%d",
          available() ? 1 : 0, m_buttonsAvailable ? 1 : 0,
          m_displayAvailable ? 1 : 0, m_servosAvailable ? 1 : 0,
          m_remoteAvailable ? 1 : 0);
}

VcrHardwareController::~VcrHardwareController() {
    closeRemote();
    if (m_displayIo) {
        {
            std::lock_guard<std::mutex> lock(m_displayIo->mutex);
            m_displayIo->stopping = true;
        }
        m_displayIo->changed.notify_one();
    }
}

void VcrHardwareController::loadConfig() {
    QStringList candidates;
    candidates << m_dataRoot + "/vcr-hardware.json"
               << m_appRoot + "/config/vcr-hardware.json";

    for (const QString &path : candidates) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            continue;
        QJsonParseError error;
        const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &error);
        if (error.error == QJsonParseError::NoError && doc.isObject()) {
            const QJsonObject root = doc.object();
            m_buttonsConfig = root.value("buttons").toObject().toVariantMap();
            QVariantMap buttonPins = m_buttonsConfig.value("pins").toMap();
            const QVariantMap navigationPins = {
                {"reserve1", 10}, {"reserve2", 7}, {"reserve3", 8}, {"time_toggle", 20}
            };
            for (auto it = navigationPins.cbegin(); it != navigationPins.cend(); ++it) {
                if (!buttonPins.contains(it.key()))
                    buttonPins.insert(it.key(), it.value());
            }
            m_buttonsConfig.insert("pins", buttonPins);
            m_displayConfig = root.value("display").toObject().toVariantMap();
            m_servosConfig = root.value("servos").toObject().toVariantMap();
            m_remoteConfig = root.value("remote").toObject().toVariantMap();
            // Old configs saved the wrong default (true) under "direction_inverted". Drop it so
            // they pick up the correct direction; the setting now lives under "inverted".
            QVariantMap encoder = m_remoteConfig.value("encoder").toMap();
            if (encoder.remove("direction_inverted") > 0)
                m_remoteConfig["encoder"] = encoder;
            // Saved configs may map Play to STOP: it is one key press away from PLAY_PAUSE in
            // the menu. Repair it once; the marker keeps a later choice of the user.
            if (!m_remoteConfig.value("play_checked").toBool()) {
                QVariantMap buttons = m_remoteConfig.value("buttons").toMap();
                if (buttons.value("PLAY").toString().trimmed().toUpper() == "STOP") {
                    qInfo("[vcr.remote] mapping of PLAY corrected from STOP to PLAY_PAUSE");
                    buttons["PLAY"] = "PLAY_PAUSE";
                    m_remoteConfig["buttons"] = buttons;
                }
                m_remoteConfig["play_checked"] = true;
            }
            m_soundsConfig = root.value("sounds").toObject().toVariantMap();
            m_soundsEnabled = m_soundsConfig.value("enabled", true).toBool();
            m_soundsVolume = qBound(0, m_soundsConfig.value("volume", 100).toInt(), 100);
            m_ejectSoundDelayMs = qBound(0, m_soundsConfig.value("eject_delay_ms", 0).toInt(), 5000);
            m_soundsDevice = m_soundsConfig.value("device", "plughw:CARD=sndrpihifiberry,DEV=0").toString();
            qInfo("[vcr.hardware] config loaded: %s", qPrintable(path));
            return;
        }
    }

    m_buttonsConfig = {
        {"enabled", true},
        {"pins", QVariantMap{
            {"play_pause", 27}, {"stop", 17}, {"ff", 23}, {"rw", 22},
            {"next", 25}, {"prev", 24}, {"go_start", 26}, {"eject", 5},
            {"load", 6}, {"load_endstop", 0}, {"reset", 16},
            {"reserve1", 10}, {"reserve2", 7}, {"reserve3", 8}, {"time_toggle", 20}
        }}
    };
    m_displayConfig = {{"enabled", true}, {"bus", 1}, {"address", "0x3C"}};
    m_servosConfig = {{"enabled", true}, {"pwm_chip", "pwmchip0"}};
    m_remoteConfig = {{"enabled", true}, {"name", "VCR_REMOTE"}, {"channel", 1}};
    m_soundsConfig = {{"enabled", true}, {"volume", 100}, {"eject_delay_ms", 0}, {"device", "plughw:CARD=sndrpihifiberry,DEV=0"}};
    m_soundsEnabled = true;
    m_soundsVolume = 100;
    m_soundsDevice = "plughw:CARD=sndrpihifiberry,DEV=0";
}

bool VcrHardwareController::readSysfsValue(const QString &path, QString &value) const {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    value = QString::fromLatin1(file.readAll()).trimmed();
    return true;
}

// Maps the GPIO registers of a Pi 4 or older. The buttons are polled ten times a second, also
// during playback: reading a register costs nothing, while gpioget is a new process per button.
void VcrHardwareController::openGpioRegisters() {
#ifdef Q_OS_LINUX
    if (m_gpioRegisters)
        return;
    QFile model("/proc/device-tree/model");
    if (model.open(QIODevice::ReadOnly) && model.readAll().startsWith("Raspberry Pi 5"))
        return;   // different GPIO controller
    const int fd = ::open("/dev/gpiomem", O_RDONLY | O_SYNC | O_CLOEXEC);
    if (fd < 0)
        return;
    void *map = ::mmap(nullptr, 4096, PROT_READ, MAP_SHARED, fd, 0);
    ::close(fd);
    if (map == MAP_FAILED)
        return;
    m_gpioRegisters = static_cast<const volatile quint32 *>(map);
    qInfo("[vcr.gpio] reading buttons from the GPIO registers");
#endif
}

bool VcrHardwareController::readGpioRegister(int bcmPin) const {
    constexpr int kLevelRegister = 0x34 / 4;   // GPLEV0
    return (m_gpioRegisters[kLevelRegister] >> bcmPin) & 1;
}

bool VcrHardwareController::readGpiodValue(int bcmPin, QString &value) const {
#ifdef Q_OS_LINUX
    if (m_gpioRegisters && bcmPin >= 0 && bcmPin < 32) {
        value = readGpioRegister(bcmPin) ? QStringLiteral("1") : QStringLiteral("0");
        return true;
    }
    const int resolvedPin = resolveGpioPin(bcmPin);
    const QStringList sysfsCandidates = {
        QString("/sys/class/gpio/gpio%1/value").arg(resolvedPin),
        QString("/sys/class/gpio/gpio%1/value").arg(bcmPin)
    };
    for (const QString &path : sysfsCandidates) {
        QString raw;
        if (readSysfsValue(path, raw) && (raw == "0" || raw == "1")) {
            value = raw;
            return true;
        }
    }

    const QString executable = QStandardPaths::findExecutable("gpioget");
    if (executable.isEmpty())
        return false;

    const QString chip = m_gpioChipName.isEmpty() ? QStringLiteral("gpiochip0") : m_gpioChipName;

    int offset = bcmPin;
    const QString name = "/sys/class/gpio/" + chip;
    QString baseText;
    if (readSysfsValue(name + "/base", baseText)) {
        bool ok = false;
        const int base = baseText.toInt(&ok);
        if (ok) offset = bcmPin - base;
    }

    const QList<QStringList> commands = {
        {"-c", chip, QString::number(offset)},
        {"--chip", chip, QString::number(offset)}
    };
    for (const QStringList &args : commands) {
        QProcess process;
        process.start(executable, args);
        if (!process.waitForStarted(500) || !process.waitForFinished(500))
            continue;
        if (process.exitCode() != 0) {
            static qint64 lastDetailLog = 0;
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            if (now - lastDetailLog > 5000) {
                lastDetailLog = now;
                qWarning("[vcr.gpio] gpioget bcm=%d chip=%s offset=%d args=%s command failed: %s",
                         bcmPin, qPrintable(chip), offset, qPrintable(args.join(' ')),
                         qPrintable(QString::fromUtf8(process.readAllStandardError()).trimmed()));
            }
            continue;
        }

        const QString output = QString::fromUtf8(process.readAllStandardOutput()).trimmed();
        QRegularExpression rx("([01])\\s*$");
        QRegularExpressionMatch match = rx.match(output);
        if (match.hasMatch()) {
            value = match.captured(1);
            return true;
        }
    }

    const QString sysfsValuePath = QString("/sys/class/gpio/gpio%1/value").arg(resolvedPin);
    QString sysfsValue;
    if (readSysfsValue(sysfsValuePath, sysfsValue)) {
        if (sysfsValue == "0" || sysfsValue == "1") {
            value = sysfsValue;
            qInfo("[vcr.gpio] gpioget unavailable; BCM%d read via sysfs GPIO%d=%s",
                  bcmPin, resolvedPin, qPrintable(value));
            return true;
        }
    }
#else
    Q_UNUSED(bcmPin); Q_UNUSED(value);
#endif
    return false;
}

bool VcrHardwareController::writeSysfsValue(const QString &path, const QString &value) const {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        qWarning("[vcr.hardware] sysfs open failed path=%s error=%s",
                 qPrintable(path), qPrintable(file.errorString()));
        return false;
    }
    const QByteArray bytes = value.toLatin1();
    if (file.write(bytes) != bytes.size()) {
        qWarning("[vcr.hardware] sysfs write failed path=%s error=%s",
                 qPrintable(path), qPrintable(file.errorString()));
        return false;
    }
    return true;
}

int VcrHardwareController::resolveGpioPin(int bcmPin) const {
#ifdef Q_OS_LINUX
    struct ChipInfo { int base; int ngpio; QString label; };
    QVector<ChipInfo> chips;
    QDir gpioDir("/sys/class/gpio");
    const QStringList names = gpioDir.entryList({"gpiochip*"}, QDir::Dirs);
    for (const QString &name : names) {
        QString baseValue;
        QString ngpioValue;
        QString label;
        const QString chipDir = "/sys/class/gpio/" + name;
        readSysfsValue(chipDir + "/base", baseValue);
        readSysfsValue(chipDir + "/ngpio", ngpioValue);
        readSysfsValue(chipDir + "/label", label);
        bool baseOk = false;
        bool ngpioOk = false;
        const int base = baseValue.toInt(&baseOk);
        const int ngpio = ngpioValue.toInt(&ngpioOk);
        if (baseOk && ngpioOk && ngpio > 0)
            chips.append({base, ngpio, label.toLower()});
    }

    for (const ChipInfo &chip : chips) {
        if (chip.base <= bcmPin && bcmPin < chip.base + chip.ngpio)
            return bcmPin;
    }

    for (const ChipInfo &chip : chips) {
        if (!chip.label.contains("pinctrl"))
            continue;
        const int candidate = chip.base + bcmPin;
        for (const ChipInfo &other : chips) {
            if (other.base <= candidate && candidate < other.base + other.ngpio)
                return candidate;
        }
    }
    for (const ChipInfo &chip : chips) {
        if (!chip.label.contains("bcm") && !chip.label.contains("raspberry"))
            continue;
        const int candidate = chip.base + bcmPin;
        for (const ChipInfo &other : chips) {
            if (other.base <= candidate && candidate < other.base + other.ngpio)
                return candidate;
        }
    }
#endif
    return bcmPin;
}

bool VcrHardwareController::applyPullUp(int bcmPin) {
#ifdef Q_OS_LINUX
    const QStringList programs = {"pinctrl", "raspi-gpio"};
    for (const QString &program : programs) {
        const QString executable = QStandardPaths::findExecutable(program);
        if (executable.isEmpty())
            continue;
        QProcess process;
        process.start(executable, {"set", QString::number(bcmPin), "ip", "pu"});
        if (!process.waitForStarted(500) || !process.waitForFinished(500))
            continue;
        if (process.exitCode() == 0) {
            qInfo("[vcr.gpio] BCM%d pull-up applied via %s", bcmPin, qPrintable(program));
            return true;
        }
        qWarning("[vcr.gpio] BCM%d pull-up failed via %s: %s",
                 bcmPin, qPrintable(program),
                 qPrintable(QString::fromUtf8(process.readAllStandardError()).trimmed()));
    }
#else
    Q_UNUSED(bcmPin);
#endif
    qWarning("[vcr.gpio] BCM%d pull-up not applied: pinctrl/raspi-gpio unavailable", bcmPin);
    return false;
}

QString VcrHardwareController::findGpioChip() {
#ifdef Q_OS_LINUX
    if (QStandardPaths::findExecutable("gpioget").isEmpty()) {
        qWarning("[vcr.gpio] gpioget not found");
        return {};
    }

    const QStringList chips = QDir("/dev").entryList({"gpiochip*"}, QDir::System);

    for (const QString &chip : chips) {
        QString baseText;
        int offset = 27;
        if (readSysfsValue("/sys/class/gpio/" + chip + "/base", baseText)) {
            bool ok = false;
            const int base = baseText.toInt(&ok);
            if (ok) {
                const int sysfsValue = 27 - base;
                if (sysfsValue >= 0) offset = sysfsValue;
            }
        }
        QProcess probe;
        probe.start(QStandardPaths::findExecutable("gpioget"), {"-c", chip, QString::number(offset)});
        if (probe.waitForStarted(500) && probe.waitForFinished(500) && probe.exitCode() == 0) {
            qInfo("[vcr.gpio] using %s", qPrintable(chip));
            return chip;
        }
    }

    if (chips.contains("gpiochip0")) {
        qInfo("[vcr.gpio] using gpiochip0 fallback");
        return "gpiochip0";
    }
    if (!chips.isEmpty()) {
        qInfo("[vcr.gpio] using %s", qPrintable(chips.first()));
        return chips.first();
    }
#else
#endif
    qWarning("[vcr.gpio] no /dev/gpiochip* devices found");
    return {};
}

bool VcrHardwareController::exportGpio(int pin) {
#ifdef Q_OS_LINUX
    const QString gpioDir = QString("/sys/class/gpio/gpio%1").arg(pin);
    if (QDir(gpioDir).exists())
        return true;
    return writeSysfsValue("/sys/class/gpio/export", QString::number(pin));
#else
    Q_UNUSED(pin);
    return false;
#endif
}

void VcrHardwareController::initButtons() {
    if (!m_buttonsConfig.value("enabled", true).toBool())
        return;

    QVariantMap pins;
    if (m_buttonsConfig.contains("pins"))
        pins = m_buttonsConfig.value("pins").toMap();

    const QStringList names = {"play_pause", "stop", "ff", "rw", "next", "prev",
                               "go_start", "eject", "load", "load_endstop", "reset",
                               "reserve1", "reserve2", "reserve3", "time_toggle"};
    const QHash<QString, QString> events = {
        {"play_pause", "PLAY_PAUSE"}, {"stop", "STOP"}, {"ff", "FF"}, {"rw", "RW"},
        {"next", "NEXT"}, {"prev", "PREV"}, {"go_start", "GO_START"},
        {"eject", "EJECT"}, {"load", "LOAD"}, {"load_endstop", "LOAD_STOP"},
        {"reset", "RESET"},
        {"reserve1", "UP"}, {"reserve2", "DOWN"}, {"reserve3", "BACK"},
        {"time_toggle", "TIME_TOGGLE"}
    };

    openGpioRegisters();
    m_gpioChipName = findGpioChip();
    if (m_gpioChipName.isEmpty() && !m_gpioRegisters) {
        qWarning("[vcr.gpio] gpioget unavailable or no usable gpiochip; physical buttons disabled");
        m_buttonsAvailable = false;
        return;
    }
    qInfo("[vcr.gpio] using gpiod chip=%s", qPrintable(m_gpioChipName));

    for (const QString &name : names) {
        int pin = pins.value(name).toInt();
        if (pin < 0)
            continue;

        // GPIO20 is the I2S capture input. The DAC only plays, so a button may use it.
        if (pin == 18 || pin == 19 || pin == 21) {
            qInfo("[vcr.gpio] skipping BCM%d for button=%s because it is reserved for I2S audio",
                  pin, qPrintable(name));
            continue;
        }

        applyPullUp(pin);
        if (!m_gpioRegisters) {
            const int resolvedPin = resolveGpioPin(pin);
            exportGpio(resolvedPin);
            writeSysfsValue(QString("/sys/class/gpio/gpio%1/direction").arg(resolvedPin), "in");
            writeSysfsValue(QString("/sys/class/gpio/gpio%1/active_low").arg(resolvedPin), "0");
        }
        ButtonMapping button;
        button.name = name;
        button.pin = pin;
        button.event = events.value(name, name.toUpper());
        button.debounceMs = name == "eject" ? 80 : (name == "load_endstop" ? 30 : 50);
        button.activeLow = true;

        QString value;
        if (readGpiodValue(pin, value)) {
            const bool pressed = value == "0";
            button.lastRaw = pressed;
            button.stable = pressed;
            qInfo("[vcr.gpio] init name=%s bcm=%d raw=%s pressed=%d",
                  qPrintable(button.name), pin, qPrintable(value), pressed ? 1 : 0);
        } else {
            qWarning("[vcr.gpio] init name=%s bcm=%d gpioget failed",
                     qPrintable(button.name), pin);
        }

        m_buttons.push_back(button);
        if (name == "load")
            m_loadPin = pin;
        if (name == "load_endstop")
            m_loadEndstopPin = pin;
    }

    m_buttonsAvailable = !m_buttons.empty();
}

void VcrHardwareController::pollHardware() {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_buttons.empty())
        return;

    QElapsedTimer pollElapsed;
    pollElapsed.start();
    for (ButtonMapping &button : m_buttons) {
        QString value;
        QElapsedTimer readElapsed;
        readElapsed.start();
        const bool readOk = readGpiodValue(button.pin, value);
        if (readElapsed.elapsed() >= 250) {
            static qint64 lastSlowReadLog = 0;
            const qint64 logTime = QDateTime::currentMSecsSinceEpoch();
            if (logTime - lastSlowReadLog >= 5000) {
                lastSlowReadLog = logTime;
                qWarning("[vcr.gpio] slow read name=%s bcm=%d duration_ms=%lld success=%d",
                         qPrintable(button.name), button.pin,
                         static_cast<long long>(readElapsed.elapsed()), readOk ? 1 : 0);
            }
        }
        if (!readOk) {
            static qint64 lastGpiodError = 0;
            if (now - lastGpiodError > 5000) {
                lastGpiodError = now;
                qWarning("[vcr.gpio] gpioget read failed for bcm=%d chip=%s",
                     button.pin, qPrintable(m_gpioChipName));
            }
            continue;
        }

        const bool pressed = button.activeLow ? (value == "0") : (value == "1");
        if (button.name == "load")
            m_loadSwitchActive = pressed;
        else if (button.name == "load_endstop") {
            m_loadEndstopActive = pressed;
            if (pressed && m_servoSequence == ServoSequence::Load) {
                qWarning("[vcr.hardware] LOAD endstop raw active; immediate calibrated stop pulse");
                setPwmPulse(m_servo1Dir, m_servo1StopPulseUs);
                m_servoSequence = ServoSequence::None;
            }
        }
        if (pressed != button.lastRaw) {
            button.lastRaw = pressed;
            button.lastChangeMs = now;
            qInfo("[vcr.gpio] raw transition name=%s bcm=%d raw=%s pressed=%d",
                  qPrintable(button.name), button.pin,
                  qPrintable(value), pressed ? 1 : 0);
        }
        if (pressed != button.stable && now - button.lastChangeMs >= button.debounceMs) {
            button.stable = pressed;
            if (pressed) {
                recordActivity();
                qInfo("[vcr.gpio] stable pressed name=%s bcm=%d event=%s",
                      qPrintable(button.name), button.pin,
                      qPrintable(button.event));
                qInfo("[vcr.hardware] GPIO edge pressed: %s BCM=%d",
                      qPrintable(button.name), button.pin);
                if (button.name == "load") {
                    m_loadSwitchActive = true;
                }
                else if (button.name == "load_endstop") {
                    m_loadEndstopActive = true;
                    stopLoad();
                }

                if (button.event == "EJECT")
                    triggerEject();
                else if (button.event == "LOAD")
                    triggerLoad();
                else if (button.event == "LOAD_STOP")
                    emit actionRequested("LOAD_STOP");
                else
                    emit actionRequested(button.event);
                renderDisplay();
            } else {
                qInfo("[vcr.gpio] stable released name=%s bcm=%d event=%s",
                      qPrintable(button.name), button.pin,
                      qPrintable(button.event));
                qInfo("[vcr.hardware] GPIO edge released: %s BCM=%d",
                      qPrintable(button.name), button.pin);
                    emit actionReleased(button.event);
                if (button.name == "load") {
                    m_loadSwitchActive = false;
                    m_loadSwitchConsumed = false;
                    renderDisplay();
                } else if (button.name == "load_endstop") {
                    m_loadEndstopActive = false;
                    renderDisplay();
                }
            }
            emit stateChanged();
        }
    }
    if (pollElapsed.elapsed() >= 250) {
        static qint64 lastSlowPollLog = 0;
        const qint64 logTime = QDateTime::currentMSecsSinceEpoch();
        if (logTime - lastSlowPollLog >= 5000) {
            lastSlowPollLog = logTime;
            qWarning("[vcr.gpio] slow poll duration_ms=%lld buttons=%llu",
                     static_cast<long long>(pollElapsed.elapsed()),
                     static_cast<unsigned long long>(m_buttons.size()));
        }
    }
}

void VcrHardwareController::initDisplay() {
    if (!m_displayConfig.value("enabled", true).toBool())
        return;
    m_displayBrightness = qBound(0, m_displayConfig.value("brightness", 207).toInt(), 255);
    m_displayDimBrightness = qBound(0, m_displayConfig.value("dim_brightness", 8).toInt(), 255);
    m_displayDimTimeoutMin = qBound(0, m_displayConfig.value("dim_timeout_min", 0).toInt(), 120);
    m_displayPixelShiftPx = qBound(0, m_displayConfig.value("pixel_shift_px", 1).toInt(), 4);
    m_clockShowSeconds = m_displayConfig.value("clock_show_seconds", true).toBool();
    m_clockColonBlink = m_displayConfig.value("clock_colon_blink", true).toBool();
    m_clockMode = m_displayConfig.value("clock_mode", "manual").toString().trimmed().toLower();
    if (m_clockMode != "ntp")
        m_clockMode = "manual";

    // The VCR clock intentionally starts at 00:00:00 on every boot.
    // NTP mode uses the system clock; manual mode continues from 00:00 or a
    // value entered in VCR Hardware settings.
    m_manualClockOriginMs = QDateTime::currentMSecsSinceEpoch();
    m_manualClockStartSeconds = 0;
#ifdef Q_OS_LINUX
    const int bus = m_displayConfig.value("bus", 1).toInt();
    QString address = m_displayConfig.value("address", "0x3C").toString().trimmed();
    bool ok = false;
    int parsed = address.startsWith("0x", Qt::CaseInsensitive)
                     ? address.mid(2).toInt(&ok, 16)
                     : address.toInt(&ok, 10);
    if (!ok)
        parsed = 0x3C;

    m_displayIo = std::make_shared<DisplayIoState>();
    const auto io = m_displayIo;
    std::thread([io, bus, parsed] {
        const QString path = QString("/dev/i2c-%1").arg(bus);
        const int fd = ::open(qPrintable(path), O_RDWR);
        if (fd < 0) {
            qWarning("[vcr.display] cannot open %s: %s", qPrintable(path), std::strerror(errno));
            io->failed = true;
            return;
        }
        if (::ioctl(fd, kI2cSlave, parsed) < 0) {
            qWarning("[vcr.display] cannot select address 0x%02X: %s", parsed, std::strerror(errno));
            io->failed = true;
            ::close(fd);
            return;
        }
        const auto writePacket = [io, fd](const unsigned char *data, size_t size) {
            io->writeStartedMs = steadyMilliseconds();
            const ssize_t written = ::write(fd, data, size);
            io->writeStartedMs = 0;
            if (written != static_cast<ssize_t>(size)) {
                qWarning("[vcr.display] I2C write failed: %s", std::strerror(errno));
                io->failed = true;
                return false;
            }
            return true;
        };
        const auto writeBrightness = [&writePacket](int brightness) {
            const unsigned char command[] = {0x00, 0x81};
            const unsigned char value[] = {0x00, static_cast<unsigned char>(brightness)};
            if (!writePacket(command, sizeof(command)) || !writePacket(value, sizeof(value)))
                return false;
            qInfo("[vcr.display] brightness sent=%d", brightness);
            return true;
        };
        const unsigned char commands[] = {
            0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40,
            0x8D, 0x14, 0x20, 0x00, 0xA1, 0xC8, 0xDA, 0x12,
            0x81, 0x00, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6, 0xAF
        };
        for (unsigned char command : commands) {
            const unsigned char data[] = {0x00, command};
            if (!writePacket(data, sizeof(data))) {
                ::close(fd);
                return;
            }
        }
        for (;;) {
            std::vector<unsigned char> frame;
            int brightness = -1;
            {
                std::unique_lock<std::mutex> lock(io->mutex);
                io->changed.wait(lock, [&] { return io->stopping || io->framePending || io->brightnessPending; });
                if (io->stopping)
                    break;
                if (io->brightnessPending) {
                    brightness = io->brightness;
                    io->brightnessPending = false;
                }
                if (io->framePending) {
                    frame.swap(io->frame);
                    io->framePending = false;
                }
            }
            if (brightness >= 0 && !writeBrightness(brightness))
                break;
            if (!frame.empty()) {
                const unsigned char commands[] = {0x21, 0x00, 127, 0x22, 0x00, 7};
                for (unsigned char command : commands) {
                    const unsigned char data[] = {0x00, command};
                    if (!writePacket(data, sizeof(data)))
                        break;
                }
            }
            for (int page = 0; page < 8 && !frame.empty() && !io->failed; ++page) {
                int pendingBrightness = -1;
                {
                    std::lock_guard<std::mutex> lock(io->mutex);
                    if (io->brightnessPending) {
                        pendingBrightness = io->brightness;
                        io->brightnessPending = false;
                    }
                }
                if (pendingBrightness >= 0 && !writeBrightness(pendingBrightness))
                    break;
                unsigned char packet[129];
                packet[0] = 0x40;
                std::memcpy(packet + 1, frame.data() + page * 128, 128);
                if (!writePacket(packet, sizeof(packet)))
                    break;
            }
            if (io->failed)
                break;
        }
        ::close(fd);
    }).detach();

    m_i2cAddress = parsed;
    m_displayAvailable = true;
    applyDisplayBrightness(m_displayBrightness);
    m_nextPixelShiftMs = QDateTime::currentMSecsSinceEpoch() + 60000;
    renderDisplay();
#endif
}

void VcrHardwareController::setPixel(int x, int y, bool on) {
    x += m_displayPixelShiftOffset;
    if (x < 0 || x >= 128 || y < 0 || y >= 64)
        return;
    const int index = x + (y / 8) * 128;
    const unsigned char bit = 1 << (y & 7);
    if (on)
        m_displayBuffer[index] |= bit;
    else
        m_displayBuffer[index] &= static_cast<unsigned char>(~bit);
}

void VcrHardwareController::drawRect(int x, int y, int w, int h, bool on) {
    if (w <= 0 || h <= 0)
        return;
    for (int xx = x; xx < x + w; ++xx) {
        setPixel(xx, y, on);
        setPixel(xx, y + h - 1, on);
    }
    for (int yy = y; yy < y + h; ++yy) {
        setPixel(x, yy, on);
        setPixel(x + w - 1, yy, on);
    }
}

void VcrHardwareController::drawFillRect(int x, int y, int w, int h, bool on) {
    for (int yy = y; yy < y + h; ++yy)
        for (int xx = x; xx < x + w; ++xx)
            setPixel(xx, yy, on);
}

void VcrHardwareController::drawText(int x, int y, const QString &text) {
    int cursor = x;
    for (const QChar &ch : text.toUpper()) {
        QString pattern = kFont3x5.value(ch, kFont3x5.value(' '));
        for (int row = 0; row < 5; ++row) {
            for (int col = 0; col < 3; ++col) {
                const int index = row * 3 + col;
                if (index < pattern.size() && pattern[index] == '1')
                    setPixel(cursor + col, y + row, true);
            }
        }
        cursor += 4;
        if (cursor >= 128)
            break;
    }
}

void VcrHardwareController::clearDisplayBuffer() {
    std::fill(m_displayBuffer.begin(), m_displayBuffer.end(), 0);
}

void VcrHardwareController::flushDisplay() {
    if (!m_displayIo || m_displayIo->failed)
        return;
    {
        std::lock_guard<std::mutex> lock(m_displayIo->mutex);
        m_displayIo->frame = m_displayBuffer;
        m_displayIo->framePending = true;
    }
    m_displayIo->changed.notify_one();
}

void VcrHardwareController::drawDigit7(int x, int y, QChar digit,
                                       int width, int height, int thickness) {
    static const QHash<QChar, QString> segments = {
        {'0', "abcedf"}, {'1', "bc"}, {'2', "abged"}, {'3', "abgcd"},
        {'4', "fgbc"}, {'5', "afgcd"}, {'6', "afgecd"}, {'7', "abc"},
        {'8', "abcdefg"}, {'9', "abfgcd"}
    };
    const QString seg = segments.value(digit, {});

    if (seg.contains('a')) drawFillRect(x + thickness, y, width - 2 * thickness, thickness);
    if (seg.contains('b')) drawFillRect(x + width - thickness, y + thickness, thickness, height / 2 - thickness);
    if (seg.contains('c')) drawFillRect(x + width - thickness, y + height / 2, thickness, height / 2 - thickness);
    if (seg.contains('d')) drawFillRect(x + thickness, y + height - thickness, width - 2 * thickness, thickness);
    if (seg.contains('e')) drawFillRect(x, y + height / 2, thickness, height / 2 - thickness);
    if (seg.contains('f')) drawFillRect(x, y + thickness, thickness, height / 2 - thickness);
    if (seg.contains('g')) drawFillRect(x + thickness, y + height / 2 - thickness / 2,
                                       width - 2 * thickness, thickness);
}

void VcrHardwareController::drawColon(int x, int y) {
    drawFillRect(x, y + 6, 2, 2);
    drawFillRect(x, y + 14, 2, 2);
}

void VcrHardwareController::drawTransport(int x, int y) {
    drawFillRect(x, y + 3, 1, 3);
    drawFillRect(x + 1, y + 2, 1, 5);
    drawFillRect(x + 2, y + 1, 1, 7);

    const int px = x + 14;
    drawFillRect(px, y + 1, 1, 7);
    drawFillRect(px + 1, y + 2, 1, 5);
    drawFillRect(px + 2, y + 3, 1, 3);

    const int qx = x + 23;
    drawFillRect(qx, y + 1, 1, 7);
    drawFillRect(qx + 2, y + 1, 1, 7);

    const int fx = x + 30;
    drawFillRect(fx, y + 3, 1, 3);
    drawFillRect(fx + 1, y + 2, 1, 5);
    drawFillRect(fx + 2, y + 1, 1, 7);

    const QString state = m_playbackState.toUpper();
    if (state.contains("REW") || state == "RW") drawFillRect(x, y + 9, 7, 1);
    else if (state.contains("PLAY")) drawFillRect(px, y + 9, 3, 1);
    else if (state.contains("PAUSE")) drawFillRect(qx, y + 9, 3, 1);
    else if (state.contains("FAST") || state.contains("FF")) drawFillRect(fx, y + 9, 7, 1);
}

void VcrHardwareController::drawCassette(int x, int y) {
    const int width = 22;
    const int height = 14;
    drawFillRect(x, y, width, 1);
    drawFillRect(x, y + height - 1, width, 1);
    drawFillRect(x, y, 1, height);
    drawFillRect(x + width - 1, y, 1, height);

    const int leftCx = x + 6;
    const int rightCx = x + width - 7;
    const int cy = y + 7;
    const int radius = 3;

    auto drawCircle = [&](int cx, int cyPos, int r) {
        int px = 0;
        int py = r;
        int d = 3 - 2 * r;
        while (px <= py) {
            setPixel(cx + px, cyPos + py);
            setPixel(cx + py, cyPos + px);
            setPixel(cx - px, cyPos + py);
            setPixel(cx - py, cyPos + px);
            setPixel(cx - px, cyPos - py);
            setPixel(cx - py, cyPos - px);
            setPixel(cx + px, cyPos - py);
            setPixel(cx + py, cyPos - px);
            if (d < 0) d += 4 * px + 6;
            else { d += 4 * (px - py) + 10; --py; }
            ++px;
        }
    };

    drawCircle(leftCx, cy, radius);
    drawCircle(rightCx, cy, radius);
    drawFillRect(rightCx, cy - 2, 1, 5);
    drawFillRect(rightCx - 1, cy - 1, 3, 3);
    drawFillRect(rightCx - 2, cy, 5, 1);
    drawFillRect(leftCx, cy - radius, rightCx - leftCx + 1, 1);
}

void VcrHardwareController::drawMeter(int x, int y, double level,
                                      double &peak, int &peakHold) {
    level = qBound(0.0, level, 1.0);
    const int bars = 18;
    const int barWidth = 2;
    const int gap = 1;
    const int levelBars = qRound(level * bars);

    if (level >= peak) {
        peak = level;
        peakHold = 1;
    } else if (peakHold > 0) {
        peakHold--;
    } else {
        peak = qMax(0.0, peak - 0.30);
    }

    const int peakBar = qBound(0, bars - 1,
                                qRound(peak * bars) - 1);

    for (int i = 0; i < bars; ++i) {
        const int xx = x + i * (barWidth + gap);
        drawFillRect(xx, y, barWidth, 3, i < levelBars);
        if (i == peakBar)
            drawFillRect(xx, y + 3, barWidth, 1);
    }
}

void VcrHardwareController::renderDisplay() {
    if (!m_displayAvailable)
        return;
    clearDisplayBuffer();

    drawRect(1, 36, 126, 1);
    drawRect(1, 45, 126, 1);

    const bool showClock = m_tvMode || m_displayClockMode;
    QString timecode;
    if (showClock) {
        if (m_clockMode == "ntp") {
            timecode = QDateTime::currentDateTime().toString(m_clockShowSeconds ? "HH:mm:ss" : "HH:mm");
        } else {
            const qint64 elapsedMs = qMax<qint64>(0, QDateTime::currentMSecsSinceEpoch() - m_manualClockOriginMs);
            qint64 seconds = m_manualClockStartSeconds + elapsedMs / 1000;
            seconds %= 24 * 60 * 60;
            const int hour = int(seconds / 3600);
            const int minute = int((seconds % 3600) / 60);
            const int second = int(seconds % 60);
            timecode = m_clockShowSeconds
                ? QString::asprintf("%02d:%02d:%02d", hour, minute, second)
                : QString::asprintf("%02d:%02d", hour, minute);
        }
    } else {
        timecode = QString("%1:%2:%3")
            .arg(m_positionSeconds / 3600 % 24, 2, 10, QLatin1Char('0'))
            .arg(m_positionSeconds / 60 % 60, 2, 10, QLatin1Char('0'))
            .arg(m_positionSeconds % 60, 2, 10, QLatin1Char('0'));
    }

    const bool colonVisible = !showClock || !m_clockColonBlink ||
                              ((QDateTime::currentMSecsSinceEpoch() / 1000) % 2 == 0);

    const int digitSlots[] = {8, 21, 39, 52, 70, 83};
    const int colonSlots[] = {34, 65};
    int digitIndex = 0;
    int colonIndex = 0;
    for (int i = 0; i < timecode.size(); ++i) {
        if (timecode.at(i).isDigit()) {
            if (digitIndex < 6)
                drawDigit7(digitSlots[digitIndex], 10, timecode.at(i));
            ++digitIndex;
        } else if (timecode.at(i) == ':') {
            if (colonIndex < 2 && colonVisible)
                drawColon(colonSlots[colonIndex], 10);
            ++colonIndex;
        }
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (!m_tvMode && m_trackingUntilMs > now)
        drawText(1, 0, "TRACKING");

    // Shares the top row with TRACKING; x keeps a margin for the pixel shift.
    if (showClock && m_trackingUntilMs <= now) {
        static const char *const weekdays[] = {"MON", "TUE", "WED", "THU", "FRI", "SAT", "SUN"};
        const int day = QDate::currentDate().dayOfWeek() - 1;
        drawText(4 + day * 18, 1, weekdays[day]);
    }

    QString status;
    if (m_tvMode)
        status = m_tvChannel.isEmpty() ? QStringLiteral("TV") : m_tvChannel;
    else
        status = m_tapeLoadedName.isEmpty() ? "NO TAPE LOADED" : m_tapeLoadedName;
    // 30 characters fill the row and survive the 4 px pixel shift on both sides.
    drawText(4, 39, status.left(30).toUpper());

    if (!m_tvMode && (m_tapeLoaded || m_loadEndstopActive))
        drawCassette(100, 11);

    if (showClock)
        drawText(104, 27, "TIME");

    double targetLeft = 0.0;
    double targetRight = 0.0;
    if (m_playbackState.toUpper().contains("PLAY") && !m_playbackPaused && m_durationSeconds > 0) {
        const double phase = (m_displayTick % 80) / 80.0;
        targetLeft = 0.42 + 0.38 * (0.5 + 0.5 * std::sin(phase * 2.0 * M_PI));
        targetRight = 0.36 + 0.42 * (0.5 + 0.5 * std::sin(phase * 2.0 * M_PI + 1.2));
    } else if (m_servoSequence == ServoSequence::Eject || m_servoSequence == ServoSequence::Load) {
        targetLeft = 0.25;
        targetRight = 0.25;
    }

    if (m_playbackPaused) {
        m_vuLeft = 0.0;
        m_vuRight = 0.0;
        m_peakLeft = 0.0;
        m_peakRight = 0.0;
        m_peakHoldLeft = 0;
        m_peakHoldRight = 0;
    } else {
        m_vuLeft += (targetLeft - m_vuLeft) * 0.35;
        m_vuRight += (targetRight - m_vuRight) * 0.35;
    }

    drawText(8, 50, "L");
    drawText(8, 57, "R");
    drawMeter(14, 51, m_vuLeft, m_peakLeft, m_peakHoldLeft);
    drawMeter(14, 58, m_vuRight, m_peakRight, m_peakHoldRight);

    // VFD style: RW, STOP, PLAY, FF keep fixed slots; only the active one is lit.
    if (m_tapeLoaded && !m_tvMode) {
        constexpr int y = 52;
        const auto pointRight = [this](int x) {
            for (int c = 0; c < 5; ++c)
                drawFillRect(x + c, y + c, 1, 9 - 2 * c);
        };
        const auto pointLeft = [this](int x) {
            for (int c = 0; c < 5; ++c)
                drawFillRect(x + c, y + 4 - c, 1, 1 + 2 * c);
        };
        if (m_playbackState == "STOP") {
            drawFillRect(87, y + 1, 8, 7);
        } else if (m_shuttleDirection < 0) {
            pointLeft(73);
            pointLeft(78);
        } else if (m_shuttleDirection > 0) {
            pointRight(112);
            pointRight(117);
        } else if (m_playbackPaused) {
            drawFillRect(107, y + 1, 2, 7);
            drawFillRect(111, y + 1, 2, 7);
        } else {
            pointRight(101);
        }
    }

    ++m_displayTick;
    flushDisplay();
}

void VcrHardwareController::setPlaybackState(const QString &state,
                                             int positionSeconds,
                                             int durationSeconds,
                                             const QString &title,
                                             bool showTracking,
                                             bool tvMode) {
    const bool isTvPlayback = tvMode && state.compare("STOP", Qt::CaseInsensitive) != 0;
    if (m_playbackState == state &&
        m_positionSeconds == std::max(0, positionSeconds) &&
        m_durationSeconds == std::max(0, durationSeconds) &&
        m_tvMode == isTvPlayback &&
        (title.isEmpty() || m_title == title))
        return;

    const bool wasPlaying = m_playbackState.contains("PLAY", Qt::CaseInsensitive);
    const bool isPlaying = state.contains("PLAY", Qt::CaseInsensitive);
        qInfo("[vcr.playback] state=%s->%s position=%d duration=%d servo_sequence=%d load=%d endstop=%d",
            qPrintable(m_playbackState), qPrintable(state), positionSeconds, durationSeconds,
            static_cast<int>(m_servoSequence), m_loadSwitchActive ? 1 : 0,
            m_loadEndstopActive ? 1 : 0);
    if (!wasPlaying && isPlaying) {
        m_trackingUntilMs = 0;
        if (showTracking) {
            m_trackingUntilMs = QDateTime::currentMSecsSinceEpoch() + 2000;
            qInfo("[vcr.display] TRACKING indicator active for playback start");
            emit osdRequested(QStringLiteral("TRACKING"));
        }
        m_displayClockMode = isTvPlayback;
    }
    if (m_playbackState.compare(state, Qt::CaseInsensitive) != 0) {
        m_lastDisplayActivityMs = QDateTime::currentMSecsSinceEpoch();
        if (m_displayDimmed) {
            m_displayDimmed = false;
            applyDisplayBrightness(m_displayBrightness);
        }
    }
    m_playbackState = state;
    m_tvMode = isTvPlayback;
    if (state.compare("STOP", Qt::CaseInsensitive) == 0) {
        m_playbackPaused = false;
        m_vuLeft = 0.0;
        m_vuRight = 0.0;
        m_peakLeft = 0.0;
        m_peakRight = 0.0;
        m_peakHoldLeft = 0;
        m_peakHoldRight = 0;
    }
    m_positionSeconds = std::max(0, positionSeconds);
    // mpv reports its last position after EJECT; an ejected tape stays at zero.
    if (!m_tapeLoaded && state.compare("STOP", Qt::CaseInsensitive) == 0)
        m_positionSeconds = 0;
    m_durationSeconds = std::max(0, durationSeconds);
    if (!title.isEmpty())
        m_title = title;
    renderDisplay();
}

void VcrHardwareController::setTapeLoaded(const QString &name) {
    m_tapeLoaded = true;
    m_tapeLoadedName = name;
    emit stateChanged();
    if (!m_tvMode)
        renderDisplay();
}

void VcrHardwareController::setTvChannel(const QString &text) {
    m_tvChannel = text;
    if (m_tvMode)
        renderDisplay();
}

void VcrHardwareController::clearTapeLoaded() {
    m_tapeLoaded = false;
    m_tapeLoadedName.clear();
    emit stateChanged();
    renderDisplay();
}

void VcrHardwareController::setShuttleDirection(int direction) {
    // The tape sound runs exactly as long as the tape spools.
    if (direction != 0)
        playEffect(direction > 0 ? "ff" : "rewind");
    else if (m_soundEffect == "ff" || m_soundEffect == "rewind")
        stopEffect();
    m_shuttleDirection = direction;
    renderDisplay();
}

void VcrHardwareController::setPlaybackPaused(bool paused) {
    m_playbackPaused = paused;
    if (paused) {
        m_vuLeft = 0.0;
        m_vuRight = 0.0;
        m_peakLeft = 0.0;
        m_peakRight = 0.0;
        m_peakHoldLeft = 0;
        m_peakHoldRight = 0;
    }
    renderDisplay();
}

void VcrHardwareController::toggleDisplayClock() {
    if (m_tvMode)
        return;
    m_displayClockMode = !m_displayClockMode;
    qInfo("[vcr.display] clock mode=%s", m_displayClockMode ? "on" : "off");
    renderDisplay();
}

// Returns once the speaker is free for the next sound.
void VcrHardwareController::stopEffect() {
    m_soundEffect.clear();
    if (!m_soundProcess)
        return;
    QProcess *process = m_soundProcess;
    m_soundProcess = nullptr;
    process->disconnect(this);
    process->kill();
    process->waitForFinished(300);
    process->deleteLater();
}

void VcrHardwareController::openGameSound(QObject *owner) {
    if (!owner)
        return;
    if (!m_gameSound)
        m_gameSound = new RetroSound(this);
    m_gameSoundOwner = owner;
    connect(owner, &QObject::destroyed, this, [this] {
        if (!m_gameSoundOwner)
            m_gameSound->close();
    });
    m_gameSound->open(m_soundsDevice);
}

void VcrHardwareController::playGameSound(const QVariantList &notes, double volume) {
    if (m_gameSoundOwner && !(m_playbackQuery && m_playbackQuery()))
        m_gameSound->play(notes, volume);
}

// Returns once the speaker is free; the next game sound takes it again.
void VcrHardwareController::suspendGameSound() {
    if (m_gameSound)
        m_gameSound->suspend();
}

void VcrHardwareController::playEffect(const QString &event) {
    if (!m_soundsEnabled || m_soundsVolume <= 0)
        return;

    static const QHash<QString, QString> filenames = {
        {"load", "Load.wav"}, {"eject", "Eject.wav"}, {"stop", "stop.wav"},
        {"play", "play.wav"}, {"ff", "Ff.wav"}, {"rewind", "Rewind.wav"}
    };
    const QString fileName = filenames.value(event.toLower());
    if (fileName.isEmpty())
        return;

    const QString path = m_appRoot + "/assets/sounds/" + fileName;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning("[vcr.sound] sound file missing: %s", qPrintable(path));
        return;
    }

    QByteArray wav = file.readAll();
    file.close();
    if (wav.startsWith("RIFF") && wav.size() >= 44) {
        const quint16 format = qFromLittleEndian<quint16>(reinterpret_cast<const uchar *>(wav.constData() + 20));
        const quint16 channels = qFromLittleEndian<quint16>(reinterpret_cast<const uchar *>(wav.constData() + 22));
        if (format != 1 || channels < 1)
            qWarning("[vcr.sound] unsupported WAV format=%u channels=%u", format, channels);
    }

    if (m_soundsVolume < 100) {
        const int dataIndex = wav.indexOf("data");
        if (dataIndex >= 0 && dataIndex + 8 <= wav.size()) {
            const int dataSize = qFromLittleEndian<quint32>(
                reinterpret_cast<const uchar *>(wav.constData() + dataIndex + 4));
            const int start = dataIndex + 8;
            const int end = qMin(start + dataSize, wav.size());
            for (int i = start; i + 1 < end; i += 2) {
                const qint16 sample = qFromLittleEndian<qint16>(
                    reinterpret_cast<const uchar *>(wav.constData() + i));
                const qint16 scaled = static_cast<qint16>(
                    qBound(-32768, sample * m_soundsVolume / 100, 32767));
                qToLittleEndian(scaled, reinterpret_cast<uchar *>(wav.data() + i));
            }
        }
    }

    suspendGameSound();
    stopEffect();

    const QString aplay = QStandardPaths::findExecutable("aplay");
    if (aplay.isEmpty()) {
        qWarning("[vcr.sound] aplay not found");
        return;
    }

    m_soundProcess = new QProcess(this);
    m_soundEffect = event.toLower();
    connect(m_soundProcess, &QProcess::finished, this, [this](int exitCode) {
        const QString finished = m_soundEffect;
        stopEffect();
        // Repeat while still spooling
        if (exitCode == 0 && m_shuttleDirection != 0 && (finished == "ff" || finished == "rewind"))
            playEffect(finished);
    });
    m_soundProcess->start(aplay, {"-q", "-D", m_soundsDevice, "-t", "wav", "-"});
    if (m_soundProcess->waitForStarted(500)) {
        m_soundProcess->write(wav);
        m_soundProcess->closeWriteChannel();
    }
}

void VcrHardwareController::recordActivity() {
    m_lastDisplayActivityMs = QDateTime::currentMSecsSinceEpoch();
    if (m_displayDimmed) {
        m_displayDimmed = false;
        applyDisplayBrightness(m_displayBrightness);
        qInfo("[vcr.display] restored brightness after activity");
    }
}

void VcrHardwareController::applyDisplayBrightness(int value) {
    if (!m_displayAvailable || !m_displayIo || m_displayIo->failed) {
        qWarning("[vcr.display] cannot queue brightness=%d: OLED unavailable", value);
        return;
    }
    {
        std::lock_guard<std::mutex> lock(m_displayIo->mutex);
        m_displayIo->brightness = qBound(0, value, 255);
        m_displayIo->brightnessPending = true;
    }
    qInfo("[vcr.display] brightness queued=%d", qBound(0, value, 255));
    m_displayIo->changed.notify_one();
}

void VcrHardwareController::updateDisplayMaintenance() {
    if (!m_displayAvailable)
        return;
    if (m_displayIo && m_displayIo->failed) {
        m_displayAvailable = false;
        qWarning("[vcr.display] OLED disabled after I2C error");
        emit stateChanged();
        return;
    }
    const qint64 writeStartedMs = m_displayIo ? m_displayIo->writeStartedMs.load() : 0;
    if (writeStartedMs && steadyMilliseconds() - writeStartedMs > 3000) {
        if (!m_displayStallLogged) {
            m_displayStallLogged = true;
            qWarning("[vcr.display] OLED I2C write is blocked; display updates are pending");
        }
    } else {
        m_displayStallLogged = false;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_tvMode || m_displayClockMode)
        renderDisplay();
    if (m_displayDimTimeoutMin > 0 && !m_displayDimmed &&
        now - m_lastDisplayActivityMs >= qint64(m_displayDimTimeoutMin) * 60000) {
        m_displayDimmed = true;
        applyDisplayBrightness(m_displayDimBrightness);
        qInfo("[vcr.display] dimmed after %d idle minutes", m_displayDimTimeoutMin);
    }
    if (m_displayPixelShiftPx > 0 && now >= m_nextPixelShiftMs) {
        static const int shiftPattern[] = {0, 1, 0, -1};
        m_displayPixelShiftStep = (m_displayPixelShiftStep + 1) % 4;
        m_displayPixelShiftOffset = shiftPattern[m_displayPixelShiftStep] * m_displayPixelShiftPx;
        m_nextPixelShiftMs = now + 60000;
        renderDisplay();
    } else if (m_trackingUntilMs > 0 && now >= m_trackingUntilMs) {
        m_trackingUntilMs = 0;
        renderDisplay();
    }
}

bool VcrHardwareController::initPwmChannel(const QString &chipDir,
                                           int channel,
                                           int periodNs,
                                           QString &channelDir) {
#ifdef Q_OS_LINUX
    channelDir = chipDir + QString("/pwm%1").arg(channel);
    qInfo("[vcr.servo] initialize pid=%lld channel=%s period_ns=%d",
          static_cast<long long>(QCoreApplication::applicationPid()),
          qPrintable(channelDir), periodNs);
    preparePwmChannel(QFileInfo(chipDir).fileName(), channel);
    if (!QDir(channelDir).exists()) {
        const bool exportOk = writeSysfsValue(chipDir + "/export", QString::number(channel));
        qInfo("[vcr.hardware] PWM export channel=%d result=%d", channel, exportOk ? 1 : 0);
    }

    for (int i = 0; i < 200 && !QDir(channelDir).exists(); ++i)
        QThread::msleep(10);
    if (!QDir(channelDir).exists())
        return false;

    if (!writeSysfsValue(channelDir + "/enable", "0") ||
        !writeSysfsValue(channelDir + "/duty_cycle", "0") ||
        !writeSysfsValue(channelDir + "/period", QString::number(periodNs)) ||
        !writeSysfsValue(channelDir + "/enable", "1")) {
        qWarning("[vcr.hardware] PWM write failed channel=%s", qPrintable(channelDir));
        return false;
    }

    QString enableValue;
    QString periodValue;
    if (!readSysfsValue(channelDir + "/enable", enableValue) ||
        !readSysfsValue(channelDir + "/period", periodValue)) {
        qWarning("[vcr.hardware] PWM readback failed channel=%s", qPrintable(channelDir));
        return false;
    }
    qInfo("[vcr.hardware] PWM ready channel=%s enable=%s period=%s",
          qPrintable(channelDir), qPrintable(enableValue), qPrintable(periodValue));
    return true;
#else
    Q_UNUSED(chipDir); Q_UNUSED(channel); Q_UNUSED(periodNs); channelDir.clear();
    return false;
#endif
}

bool VcrHardwareController::preparePwmChannel(const QString &chip, int channel) {
#ifdef Q_OS_LINUX
    const QString helper = QStringLiteral("/usr/local/libexec/siwwm-pwm-prepare");
    if (!QFileInfo::exists(helper))
        return false;
    QProcess process;
    process.start(QStringLiteral("/usr/bin/sudo"),
                  {QStringLiteral("-n"), helper, chip, QString::number(channel)});
    if (!process.waitForStarted(1000) || !process.waitForFinished(3000))
        return false;
    if (process.exitCode() != 0) {
        qWarning("[vcr.hardware] PWM prepare failed chip=%s channel=%d: %s",
                 qPrintable(chip), channel,
                 qPrintable(QString::fromUtf8(process.readAllStandardError()).trimmed()));
        return false;
    }
    qInfo("[vcr.hardware] PWM prepared chip=%s channel=%d", qPrintable(chip), channel);
    return true;
#else
    Q_UNUSED(chip);
    Q_UNUSED(channel);
    return false;
#endif
}

bool VcrHardwareController::setPwmPulse(const QString &channelDir, int pulseUs) {
    if (channelDir.isEmpty()) {
        qWarning("[vcr.servo] pulse rejected: channel unavailable pulse_us=%d", pulseUs);
        return false;
    }
    if (m_servoSafety && channelDir == m_servo1Dir)
        return m_servoSafety->stop(pulseUs);
    const bool ok = writeSysfsValue(channelDir + "/duty_cycle", QString::number(pulseUs * 1000));
    QString duty;
    QString period;
    QString enabled;
    if (!readSysfsValue(channelDir + "/duty_cycle", duty)) duty = "unavailable";
    if (!readSysfsValue(channelDir + "/period", period)) period = "unavailable";
    if (!readSysfsValue(channelDir + "/enable", enabled)) enabled = "unavailable";
    qInfo("[vcr.servo] pid=%lld channel=%s pulse_us=%d duty_ns=%s period_ns=%s enabled=%s result=%d sequence=%d phase=%d load=%d endstop=%d",
          static_cast<long long>(QCoreApplication::applicationPid()), qPrintable(channelDir),
          pulseUs, qPrintable(duty), qPrintable(period), qPrintable(enabled), ok ? 1 : 0,
          static_cast<int>(m_servoSequence), m_servoPhase,
          m_loadSwitchActive ? 1 : 0, m_loadEndstopActive ? 1 : 0);
    return ok;
}

bool VcrHardwareController::startServo1(int pulseUs, int maxRunMs, bool loading) {
    if (!m_servoSafety) {
        qWarning("[vcr.servo] motor start refused: safety monitor unavailable");
        return false;
    }
    return m_servoSafety->start(pulseUs, m_servo1StopPulseUs, maxRunMs, loading);
}

void VcrHardwareController::initServos() {
    if (!m_servosConfig.value("enabled", true).toBool())
        return;
#ifdef Q_OS_LINUX
    QString chip = m_servosConfig.value("pwm_chip", "pwmchip0").toString();
    QString chipDir = "/sys/class/pwm/" + chip;
    if (!QDir(chipDir).exists()) {
        for (const QFileInfo &info : QDir("/sys/class/pwm").entryInfoList({"pwmchip*"}, QDir::Dirs)) {
            const QString candidate = info.filePath();
            QString npwm;
            if (readSysfsValue(candidate + "/npwm", npwm) && npwm.toInt() >= 2) {
                chip = info.fileName();
                chipDir = candidate;
                qInfo("[vcr.hardware] PWM chip fallback selected=%s npwm=%s",
                      qPrintable(chip), qPrintable(npwm));
                break;
            }
        }
    }
    if (!QDir(chipDir).exists()) {
        qWarning("[vcr.hardware] PWM chip unavailable; servo control disabled");
        m_servosAvailable = false;
        return;
    }

    m_servoPeriodNs = m_servosConfig.value("period_ns", 20000000).toInt();
    const QVariantMap servo1 = m_servosConfig.value("servo1").toMap();
    const QVariantMap servo2 = m_servosConfig.value("servo2").toMap();
    const QVariantMap eject = m_servosConfig.value("eject").toMap();

    m_servo1StopPulseUs = servo1.value("stop_pulse_us", 1480).toInt();
    m_servo1EjectPulseUs = servo1.value("eject_pulse_us", 1520).toInt();
    m_servo1LoadPulseUs = servo1.value("load_pulse_us", 1440).toInt();
    m_servo2ClosedAngle = servo2.value("closed_angle", 170).toInt();
    m_servo2OpenAngle = servo2.value("open_angle", 10).toInt();

    m_servo1EjectMaxRunMs = qRound(eject.value("servo1_max_run_sec", 1.5).toDouble() * 1000.0);
    m_ejectStartDelayMs = qRound(eject.value("start_delay_sec", 1.0).toDouble() * 1000.0);
    m_ejectDoorDelayMs = qRound(eject.value("door_delay_sec", 0.5).toDouble() * 1000.0);
    m_ejectDoorOpenHoldMs = qRound(eject.value("door_open_hold_sec", 1.5).toDouble() * 1000.0);

    const QVariantMap load = m_servosConfig.value("load").toMap();
    m_servo1LoadMaxRunMs = qRound(load.value("servo1_max_run_sec", 10.0).toDouble() * 1000.0);

    const int servo1Channel = servo1.value("pwm_channel", 1).toInt();
    const int servo2Channel = servo2.value("pwm_channel", 0).toInt();
    m_servosAvailable = initPwmChannel(chipDir, servo1Channel, m_servoPeriodNs, m_servo1Dir)
                        && initPwmChannel(chipDir, servo2Channel, m_servoPeriodNs, m_servo2Dir);
    if (!m_servosAvailable)
        return;

    // The same source as the buttons: sysfs is only exported when the registers are unavailable.
    const auto switchReader = [this](int pin) -> ServoSafetyMonitor::SwitchReader {
        if (m_gpioRegisters && pin >= 0 && pin < 32) {
            return [this, pin](bool &pressed) {
                pressed = !readGpioRegister(pin);
                return true;
            };
        }
        const QString path = QStringLiteral("/sys/class/gpio/gpio%1/value").arg(resolveGpioPin(pin));
        return [path](bool &pressed) {
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly))
                return false;
            const QByteArray value = file.readAll().trimmed();
            if (value != "0" && value != "1")
                return false;
            pressed = value == "0";
            return true;
        };
    };
    m_servoSafety = std::make_unique<ServoSafetyMonitor>(
        m_servo1Dir + "/duty_cycle", switchReader(m_loadPin), switchReader(m_loadEndstopPin));
    qInfo("[vcr.hardware] servo outputs held at duty=0 until LOAD or EJECT");
#else
    Q_UNUSED(m_servoPeriodNs);
#endif
}

QVariantMap VcrHardwareController::getServoSettings() const {
    const QVariantMap servo1 = m_servosConfig.value("servo1").toMap();
    const QVariantMap servo2 = m_servosConfig.value("servo2").toMap();
    const QVariantMap eject = m_servosConfig.value("eject").toMap();
    const QVariantMap load = m_servosConfig.value("load").toMap();

    return {
        {"stop_pulse_us", servo1.value("stop_pulse_us", m_servo1StopPulseUs)},
        {"eject_pulse_us", servo1.value("eject_pulse_us", m_servo1EjectPulseUs)},
        {"load_pulse_us", servo1.value("load_pulse_us", m_servo1LoadPulseUs)},
        {"closed_angle", servo2.value("closed_angle", m_servo2ClosedAngle)},
        {"open_angle", servo2.value("open_angle", m_servo2OpenAngle)},
        {"eject_max_run_sec", eject.value("servo1_max_run_sec", m_servo1EjectMaxRunMs / 1000.0)},
        {"eject_start_delay_sec", eject.value("start_delay_sec", m_ejectStartDelayMs / 1000.0)},
        {"door_delay_sec", eject.value("door_delay_sec", m_ejectDoorDelayMs / 1000.0)},
        {"door_open_hold_sec", eject.value("door_open_hold_sec", m_ejectDoorOpenHoldMs / 1000.0)},
        {"load_max_run_sec", load.value("servo1_max_run_sec", m_servo1LoadMaxRunMs / 1000.0)}
    };
}

bool VcrHardwareController::saveHardwareConfig() {
    QDir().mkpath(m_dataRoot);
    QString configPath = m_dataRoot + "/vcr-hardware.json";
    QJsonObject root;

    QFile file(configPath);
    if (file.open(QIODevice::ReadOnly)) {
        QJsonParseError error;
        QJsonDocument existing = QJsonDocument::fromJson(file.readAll(), &error);
        if (error.error == QJsonParseError::NoError && existing.isObject())
            root = existing.object();
        file.close();
    }

    if (root.isEmpty()) {
        const QString appConfigPath = m_appRoot + "/config/vcr-hardware.json";
        QFile appFile(appConfigPath);
        if (appFile.open(QIODevice::ReadOnly)) {
            QJsonParseError error;
            QJsonDocument existing = QJsonDocument::fromJson(appFile.readAll(), &error);
            if (error.error == QJsonParseError::NoError && existing.isObject())
                root = existing.object();
        }
    }

    root["servos"] = QJsonObject::fromVariantMap(m_servosConfig);
    root["display"] = QJsonObject::fromVariantMap(m_displayConfig);
    root["sounds"] = QJsonObject::fromVariantMap(m_soundsConfig);
    root["remote"] = QJsonObject::fromVariantMap(m_remoteConfig);

    QFile output(configPath);
    if (!output.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    output.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    output.close();
    qInfo("[vcr.hardware] hardware settings saved: %s", qPrintable(configPath));
    return true;
}

QVariantMap VcrHardwareController::getDisplaySettings() const {
    return {
        {"brightness", m_displayBrightness},
        {"dim_brightness", m_displayDimBrightness},
        {"dim_timeout_min", m_displayDimTimeoutMin},
        {"pixel_shift_px", m_displayPixelShiftPx},
        {"clock_show_seconds", m_clockShowSeconds},
        {"clock_colon_blink", m_clockColonBlink},
        {"clock_mode", m_clockMode},
        {"manual_clock_hour", (m_manualClockStartSeconds / 3600) % 24},
        {"manual_clock_minute", (m_manualClockStartSeconds / 60) % 60},
        {"manual_clock_second", m_manualClockStartSeconds % 60},
        {"ntp_status", getNtpStatus()},
        {"sound_enabled", m_soundsEnabled},
        {"sound_volume", m_soundsVolume},
        {"eject_sound_delay_ms", m_ejectSoundDelayMs}
    };
}

bool VcrHardwareController::setDisplaySetting(const QString &key, double value) {
    if (key == "brightness") {
        m_displayBrightness = qBound(0, qRound(value), 255);
        m_displayConfig["brightness"] = m_displayBrightness;
        m_lastDisplayActivityMs = QDateTime::currentMSecsSinceEpoch();
        m_displayDimmed = false;
        applyDisplayBrightness(m_displayBrightness);
    } else if (key == "dim_brightness") {
        m_displayDimBrightness = qBound(0, qRound(value), 255);
        m_displayConfig["dim_brightness"] = m_displayDimBrightness;
        if (m_displayDimmed)
            applyDisplayBrightness(m_displayDimBrightness);
    } else if (key == "dim_timeout_min") {
        m_displayDimTimeoutMin = qBound(0, qRound(value), 120);
        m_displayConfig["dim_timeout_min"] = m_displayDimTimeoutMin;
        if (m_displayDimTimeoutMin == 0) {
            m_displayDimmed = false;
            applyDisplayBrightness(m_displayBrightness);
        } else {
            updateDisplayMaintenance();
        }
    } else if (key == "clock_show_seconds") {
        m_clockShowSeconds = qRound(value) != 0;
        m_displayConfig["clock_show_seconds"] = m_clockShowSeconds;
        renderDisplay();
    } else if (key == "sound_enabled") {
        m_soundsEnabled = qRound(value) != 0;
        m_soundsConfig["enabled"] = m_soundsEnabled;
    } else if (key == "eject_sound_delay_ms") {
        m_ejectSoundDelayMs = qBound(0, qRound(value), 5000);
        m_soundsConfig["eject_delay_ms"] = m_ejectSoundDelayMs;
    } else if (key == "sound_volume") {
        m_soundsVolume = qBound(0, qRound(value), 100);
        m_soundsConfig["volume"] = m_soundsVolume;
    } else if (key == "clock_colon_blink") {
        m_clockColonBlink = qRound(value) != 0;
        m_displayConfig["clock_colon_blink"] = m_clockColonBlink;
        renderDisplay();
    } else if (key == "pixel_shift_px") {
        m_displayPixelShiftPx = qBound(0, qRound(value), 4);
        m_displayConfig["pixel_shift_px"] = m_displayPixelShiftPx;
        m_displayPixelShiftStep = 1;
        m_displayPixelShiftOffset = m_displayPixelShiftPx;
        m_nextPixelShiftMs = QDateTime::currentMSecsSinceEpoch() + 60000;
        renderDisplay();
    } else {
        return false;
    }
    return saveHardwareConfig();
}

bool VcrHardwareController::setClockMode(const QString &mode) {
    const QString normalized = mode.trimmed().toLower();
    if (normalized != "manual" && normalized != "ntp")
        return false;

    m_clockMode = normalized;
    m_displayConfig["clock_mode"] = m_clockMode;

#ifdef Q_OS_LINUX
    if (m_clockMode == "ntp") {
        QProcess process;
        process.start("timedatectl", {"set-ntp", "true"});
        process.waitForFinished(5000);
    } else {
        QProcess process;
        process.start("timedatectl", {"set-ntp", "false"});
        process.waitForFinished(5000);
        m_manualClockOriginMs = QDateTime::currentMSecsSinceEpoch();
        m_manualClockStartSeconds = 0;
    }
#endif

    renderDisplay();
    emit stateChanged();
    return saveHardwareConfig();
}

bool VcrHardwareController::setManualClock(int hour, int minute, int second) {
    hour = qBound(0, hour, 23);
    minute = qBound(0, minute, 59);
    second = qBound(0, second, 59);
    m_clockMode = "manual";
    m_manualClockStartSeconds = hour * 3600 + minute * 60 + second;
    m_manualClockOriginMs = QDateTime::currentMSecsSinceEpoch();
    m_displayConfig["clock_mode"] = "manual";
    renderDisplay();
    emit stateChanged();
    return saveHardwareConfig();
}

QString VcrHardwareController::getNtpStatus() const {
#ifdef Q_OS_LINUX
    QProcess process;
    process.start("timedatectl", {"show", "--property=NTP", "--property=NTPSynchronized", "--value"});
    if (process.waitForFinished(3000)) {
        const QStringList values = QString::fromUtf8(process.readAllStandardOutput())
            .split(QRegularExpression("\\r?\\n"), Qt::SkipEmptyParts);
        if (values.size() >= 2)
            return values.at(0) == "yes" && values.at(1) == "yes" ? QStringLiteral("SYNCED") : QStringLiteral("ENABLED / SYNCING");
        if (!values.isEmpty())
            return values.at(0) == "yes" ? QStringLiteral("ENABLED") : QStringLiteral("OFF");
    }
#endif
    return QStringLiteral("UNAVAILABLE");
}

bool VcrHardwareController::setServoSetting(const QString &key, double value) {
    QVariantMap servo1 = m_servosConfig.value("servo1").toMap();
    QVariantMap servo2 = m_servosConfig.value("servo2").toMap();
    QVariantMap eject = m_servosConfig.value("eject").toMap();
    QVariantMap load = m_servosConfig.value("load").toMap();

    if (key == "stop_pulse_us") {
        m_servo1StopPulseUs = qBound(500, qRound(value), 2400);
        servo1["stop_pulse_us"] = m_servo1StopPulseUs;
    } else if (key == "eject_pulse_us") {
        m_servo1EjectPulseUs = qBound(500, qRound(value), 2400);
        servo1["eject_pulse_us"] = m_servo1EjectPulseUs;
    } else if (key == "load_pulse_us") {
        m_servo1LoadPulseUs = qBound(500, qRound(value), 2400);
        servo1["load_pulse_us"] = m_servo1LoadPulseUs;
    } else if (key == "closed_angle") {
        m_servo2ClosedAngle = qBound(0, qRound(value), 180);
        servo2["closed_angle"] = m_servo2ClosedAngle;
    } else if (key == "open_angle") {
        m_servo2OpenAngle = qBound(0, qRound(value), 180);
        servo2["open_angle"] = m_servo2OpenAngle;
    } else if (key == "eject_max_run_sec") {
        m_servo1EjectMaxRunMs = qMax(100, qRound(value * 1000.0));
        eject["servo1_max_run_sec"] = m_servo1EjectMaxRunMs / 1000.0;
    } else if (key == "eject_start_delay_sec") {
        m_ejectStartDelayMs = qMax(0, qRound(value * 1000.0));
        eject["start_delay_sec"] = m_ejectStartDelayMs / 1000.0;
    } else if (key == "door_delay_sec") {
        m_ejectDoorDelayMs = qMax(0, qRound(value * 1000.0));
        eject["door_delay_sec"] = m_ejectDoorDelayMs / 1000.0;
    } else if (key == "door_open_hold_sec") {
        m_ejectDoorOpenHoldMs = qMax(0, qRound(value * 1000.0));
        eject["door_open_hold_sec"] = m_ejectDoorOpenHoldMs / 1000.0;
    } else if (key == "load_max_run_sec") {
        m_servo1LoadMaxRunMs = qMax(100, qRound(value * 1000.0));
        load["servo1_max_run_sec"] = m_servo1LoadMaxRunMs / 1000.0;
    } else {
        return false;
    }

    m_servosConfig["servo1"] = servo1;
    m_servosConfig["servo2"] = servo2;
    m_servosConfig["eject"] = eject;
    m_servosConfig["load"] = load;

    if (key == "stop_pulse_us" && m_servoSequence == ServoSequence::None)
        setPwmPulse(m_servo1Dir, m_servo1StopPulseUs);
    if (key == "closed_angle" && m_servoSequence == ServoSequence::None)
        setPwmPulse(m_servo2Dir, 500 + (m_servo2ClosedAngle * 1900 / 180));
    if (key == "open_angle" && m_servoSequence == ServoSequence::None)
        setPwmPulse(m_servo2Dir, 500 + (m_servo2OpenAngle * 1900 / 180));

    emit stateChanged();
    return saveHardwareConfig();
}

QVariantMap VcrHardwareController::getRemoteSettings() const {
    QVariantMap buttons = m_remoteConfig.value("buttons").toMap();
    QVariantMap encoder = m_remoteConfig.value("encoder").toMap();
    if (buttons.isEmpty()) {
        buttons = {
            {"PLAY", "PLAY_PAUSE"}, {"STOP", "STOP"}, {"FF", "FF"}, {"RW", "RW"},
            {"UP", "UP"}, {"DOWN", "DOWN"}, {"LEFT", "LEFT"}, {"RIGHT", "RIGHT"},
            {"OK", "SELECT"}, {"BACK", "BACK"}, {"CHAPTER_NEXT", "NEXT"},
            {"CHAPTER_PREV", "PREV"}
        };
    }
    return {
        {"enabled", m_remoteConfig.value("enabled", true).toBool()},
        {"name", m_remoteName},
        {"channel", m_remoteChannel},
        {"address", m_remoteAddress},
        {"deviceName", m_remoteDeviceName.isEmpty() ? m_remoteName : m_remoteDeviceName},
        {"status", m_remoteStatus},
        {"buttons", buttons},
        {"slow_seek_seconds", encoder.value("slow_seek_seconds", 1).toInt()},
        {"fast_seek_seconds", encoder.value("fast_seek_seconds", 10).toInt()},
        {"fast_trigger_steps", encoder.value("fast_trigger_steps", 10).toInt()},
        {"menu_sensitivity", encoder.value("menu_sensitivity", 100).toInt()},
        {"video_sensitivity", encoder.value("video_sensitivity", 100).toInt()},
        {"direction_inverted", encoder.value("inverted", false).toBool()}
    };
}

bool VcrHardwareController::setRemoteSetting(const QString &key, const QString &value) {
    if (key == "name") {
        m_remoteName = value.trimmed().isEmpty() ? QStringLiteral("VCR_REMOTE") : value.trimmed();
        m_remoteConfig["name"] = m_remoteName;
    } else if (key == "enabled") {
        const bool enabled = value.compare("true", Qt::CaseInsensitive) == 0 || value == "1";
        m_remoteConfig["enabled"] = enabled;
        m_remoteAvailable = enabled;
    } else {
        return false;
    }
    emit remoteStatusChanged();
    emit stateChanged();
    return saveHardwareConfig();
}

bool VcrHardwareController::setRemoteNumericSetting(const QString &key, double value) {
    QVariantMap encoder = m_remoteConfig.value("encoder").toMap();
    if (key == "channel") {
        m_remoteChannel = qBound(1, qRound(value), 30);
        m_remoteConfig["channel"] = m_remoteChannel;
    } else if (key == "slow_seek_seconds") {
        encoder["slow_seek_seconds"] = qBound(1, qRound(value), 300);
    } else if (key == "fast_seek_seconds") {
        encoder["fast_seek_seconds"] = qBound(1, qRound(value), 600);
    } else if (key == "fast_trigger_steps") {
        encoder["fast_trigger_steps"] = qBound(1, qRound(value), 100);
    } else if (key == "menu_sensitivity" || key == "video_sensitivity") {
        encoder[key] = qBound(10, qRound(value), 500);
    } else if (key == "direction_inverted") {
        encoder["inverted"] = qRound(value) != 0;
    } else {
        return false;
    }
    m_remoteConfig["encoder"] = encoder;
    emit stateChanged();
    return saveHardwareConfig();
}

bool VcrHardwareController::setRemoteButtonMapping(const QString &command, const QString &action) {
    QVariantMap buttons = m_remoteConfig.value("buttons").toMap();
    if (buttons.isEmpty()) {
        buttons = getRemoteSettings().value("buttons").toMap();
    }
    buttons[command.trimmed().toUpper()] = action.trimmed().toUpper();
    m_remoteConfig["buttons"] = buttons;
    emit stateChanged();
    return saveHardwareConfig();
}

QVariantList VcrHardwareController::getRemoteDevices() {
    QVariantList devices;
#ifdef VCR_BLUETOOTH_AVAILABLE
    auto run = [](const QStringList &args) {
        QProcess process;
        process.start("bluetoothctl", args);
        process.waitForFinished(3000);
        return QString::fromUtf8(process.readAllStandardOutput());
    };
    const QString paired = run({"devices", "Paired"});
    const QString all = run({"devices"});
    QSet<QString> pairedAddresses;
    QHash<QString, QString> knownNames;
    for (const QString &line : paired.split(QRegularExpression("\\r?\\n"))) {
        const QStringList fields = line.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        if (fields.size() >= 2) {
            const QString address = fields.at(1).toUpper();
            pairedAddresses.insert(address);
            knownNames[address] = fields.mid(2).join(" ");
        }
    }
    QSet<QString> listedAddresses;
    for (const QString &line : all.split(QRegularExpression("\\r?\\n"))) {
        const QStringList fields = line.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        int addressIndex = -1;
        for (int i = 0; i < fields.size(); ++i) {
            if (fields.at(i).contains(QRegularExpression("^[0-9A-Fa-f]{2}(:[0-9A-Fa-f]{2}){5}$"))) {
                addressIndex = i;
                break;
            }
        }
        if (addressIndex < 0)
            continue;
        QString name = fields.mid(addressIndex + 1).join(" ");
        const QString address = fields.at(addressIndex).toUpper();
        listedAddresses.insert(address);
        if (knownNames.contains(address) && name.isEmpty())
            name = knownNames.value(address);
        devices.append(QVariantMap{
            {"address", address},
            {"name", name.isEmpty() ? QStringLiteral("Unknown Device") : name},
            {"paired", pairedAddresses.contains(address)},
            {"selected", address == m_remoteAddress}
        });
    }
    for (const QVariant &live : m_discoveredRemoteDevices) {
        const QVariantMap liveMap = live.toMap();
        const QString address = liveMap.value("address").toString().toUpper();
        if (address.isEmpty() || listedAddresses.contains(address) || pairedAddresses.contains(address))
            continue;
        listedAddresses.insert(address);
        devices.append(QVariantMap{
            {"address", address},
            {"name", liveMap.value("name", QStringLiteral("Unknown Device"))},
            {"paired", false},
            {"selected", address == m_remoteAddress}
        });
    }
    for (auto it = pairedAddresses.cbegin(); it != pairedAddresses.cend(); ++it) {
        if (listedAddresses.contains(*it))
            continue;
        devices.append(QVariantMap{
            {"address", *it},
            {"name", knownNames.value(*it, QStringLiteral("Unknown Device"))},
            {"paired", true},
            {"selected", *it == m_remoteAddress}
        });
    }
#else
    Q_UNUSED(devices);
#endif
    return devices;
}

void VcrHardwareController::startRemoteDiscovery() {
#ifdef VCR_BLUETOOTH_AVAILABLE
    if (m_remoteDiscoveryRunning)
        return;

    m_remoteDiscoveryRunning = true;
    m_discoveredRemoteDevices.clear();
    m_remoteStatus = "Scanning";
    emit remoteStatusChanged();

#ifdef Q_OS_LINUX
    QProcess rfkill;
    rfkill.start("rfkill", {"unblock", "bluetooth"});
    rfkill.waitForFinished(3000);

    QProcess power;
    power.start("bluetoothctl", {"power", "on"});
    power.waitForFinished(3000);
#endif

    if (m_remoteDiscoveryProcess) {
        m_remoteDiscoveryProcess->disconnect(this);
        m_remoteDiscoveryProcess->deleteLater();
    }
    m_remoteDiscoveryProcess = new QProcess(this);
    m_remoteDiscoveryProcess->setProcessChannelMode(QProcess::MergedChannels);

    connect(m_remoteDiscoveryProcess, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError) {
                m_remoteDiscoveryRunning = false;
                m_remoteDiscoveryTimer.stop();
                m_remoteStatus = "Scan failed";
                emit remoteStatusChanged();
            });

    connect(m_remoteDiscoveryProcess, &QProcess::readyRead, this,
            [this] {
                const QString output = QString::fromUtf8(m_remoteDiscoveryProcess->readAllStandardOutput());
                for (const QString &line : output.split(QRegularExpression("\\r?\\n"))) {
                    const QString clean = line.trimmed();
                    const QStringList fields = clean.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
                    int addressIndex = -1;
                    for (int i = 0; i < fields.size(); ++i) {
                        if (fields.at(i).contains(QRegularExpression("^[0-9A-Fa-f]{2}(:[0-9A-Fa-f]{2}){5}$"))) {
                            addressIndex = i;
                            break;
                        }
                    }
                    if (addressIndex < 0)
                        continue;

                    const QString address = fields.at(addressIndex).toUpper();
                    QString name = fields.mid(addressIndex + 1).join(" ");
                    name.remove(QRegularExpression("\\s*\\[.*\\]\s*$"));
                    if (name.isEmpty() || name.startsWith("[") || name.contains("PAIR:"))
                        name = "Unknown Device";

                    bool replaced = false;
                    for (int i = 0; i < m_discoveredRemoteDevices.size(); ++i) {
                        QVariantMap map = m_discoveredRemoteDevices.at(i).toMap();
                        if (map.value("address").toString().compare(address, Qt::CaseInsensitive) == 0) {
                            map["name"] = name;
                            m_discoveredRemoteDevices[i] = map;
                            replaced = true;
                            break;
                        }
                    }
                    if (!replaced)
                        m_discoveredRemoteDevices.append(QVariantMap{{"address", address}, {"name", name}});
                    emit remoteStatusChanged();
                }
            });

    connect(m_remoteDiscoveryProcess, &QProcess::finished, this,
            [this](int, QProcess::ExitStatus) {
                if (!m_remoteDiscoveryRunning)
                    return;
                m_remoteDiscoveryRunning = false;
                m_remoteDiscoveryTimer.stop();
                m_remoteDiscoveryProcess->deleteLater();
                m_remoteDiscoveryProcess = nullptr;
                const QVariantList devices = getRemoteDevices();
                m_remoteStatus = devices.isEmpty()
                    ? QStringLiteral("Scan complete - no remote found")
                    : QStringLiteral("Scan complete");
                emit remoteStatusChanged();
                emit stateChanged();
            });

    m_remoteDiscoveryProcess->start("bluetoothctl", {"--timeout", "12", "scan", "on"});
    if (!m_remoteDiscoveryProcess->waitForStarted(3000)) {
        m_remoteDiscoveryRunning = false;
        m_remoteStatus = "Scan failed";
        emit remoteStatusChanged();
        m_remoteDiscoveryProcess->deleteLater();
        m_remoteDiscoveryProcess = nullptr;
        return;
    }

    m_remoteDiscoveryTimer.stop();
    m_remoteDiscoveryTimer.setSingleShot(true);
    m_remoteDiscoveryTimer.setInterval(15000);
    connect(&m_remoteDiscoveryTimer, &QTimer::timeout, this, [this] {
        if (!m_remoteDiscoveryRunning)
            return;
        if (m_remoteDiscoveryProcess && m_remoteDiscoveryProcess->state() != QProcess::NotRunning)
            m_remoteDiscoveryProcess->kill();
        m_remoteDiscoveryRunning = false;
        if (m_remoteDiscoveryProcess) {
            m_remoteDiscoveryProcess->deleteLater();
            m_remoteDiscoveryProcess = nullptr;
        }
        const QVariantList devices = getRemoteDevices();
        m_remoteStatus = devices.isEmpty()
            ? QStringLiteral("Scan complete - no remote found")
            : QStringLiteral("Scan complete");
        emit remoteStatusChanged();
        emit stateChanged();
    }, Qt::UniqueConnection);
    m_remoteDiscoveryTimer.start();
#else
    m_remoteStatus = "Bluetooth unavailable";
    emit remoteStatusChanged();
#endif
}

void VcrHardwareController::pairRemoteDevice(const QString &address) {
#ifdef VCR_BLUETOOTH_AVAILABLE
    if (m_remotePairing)
        return;
    for (const QVariant &device : getRemoteDevices()) {
        const QVariantMap map = device.toMap();
        if (map.value("address").toString().compare(address, Qt::CaseInsensitive) == 0) {
            m_remoteDeviceName = map.value("name").toString();
            break;
        }
    }
    m_remotePairing = true;

    // An active inquiry disturbs pairing, and its completion would overwrite the status.
    if (m_remoteDiscoveryRunning) {
        m_remoteDiscoveryRunning = false;
        m_remoteDiscoveryTimer.stop();
        if (m_remoteDiscoveryProcess) {
            m_remoteDiscoveryProcess->disconnect(this);
            m_remoteDiscoveryProcess->terminate();
        }
    }

    closeRemote();
    m_remoteStatus = "Pairing";
    emit remoteStatusChanged();
    QProcess *process = new QProcess(this);
    // BlueZ only stores the link key while an agent is registered, and "bluetoothctl pair"
    // does not register one. Keep an interactive bluetoothctl open as agent while pairing.
    QProcess *agent = new QProcess(this);
    agent->setProcessChannelMode(QProcess::MergedChannels);
    const auto stopAgent = [agent] {
        agent->disconnect();
        agent->kill();
        agent->waitForFinished(1000);
        agent->deleteLater();
    };
    const auto fail = [this, process, stopAgent](const char *reason) {
        qWarning("[vcr.remote] pairing failed: %s", reason);
        stopAgent();
        process->disconnect();
        process->deleteLater();
        m_remotePairing = false;
        m_remoteStatus = "Pairing failed";
        emit remoteStatusChanged();
    };
    connect(agent, &QProcess::errorOccurred, this, [fail](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            fail("bluetoothctl did not start");
    });
    connect(agent, &QProcess::readyRead, process, [agent, process, address, output = QByteArray()]() mutable {
        output += agent->readAll();
        if (process->state() == QProcess::NotRunning && output.contains("Agent registered")) {
            output.clear();
            process->start("bluetoothctl", {"pair", address});
        }
    });
    connect(process, &QProcess::errorOccurred, this, [fail](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            fail("bluetoothctl did not start");
    });
    connect(process, &QProcess::finished, this, [this, process, stopAgent, address](int, QProcess::ExitStatus) {
        stopAgent();
        process->deleteLater();
        m_remotePairing = false;

        // "pair" also fails for an already paired device, so check the resulting state.
        QProcess info;
        info.start("bluetoothctl", {"info", address});
        info.waitForFinished(3000);
        const QByteArray deviceInfo = info.readAllStandardOutput();
        if (deviceInfo.contains("Bonded: no"))
            qWarning("[vcr.remote] pairing with %s was not stored", qPrintable(address));
        if (!deviceInfo.contains("Paired: yes")) {
            qWarning("[vcr.remote] pairing with %s failed: %s", qPrintable(address),
                     process->readAllStandardOutput().trimmed().constData());
            m_remoteStatus = "Pairing failed";
            emit remoteStatusChanged();
            return;
        }

        QProcess trust;
        trust.start("bluetoothctl", {"trust", address});
        trust.waitForFinished(5000);

        // Do not use "bluetoothctl connect": BlueZ has no SPP profile, so it fails and
        // the link drops. The RFCOMM socket itself establishes and holds the connection.
        m_remoteAddress = address.toUpper();
        m_remoteStatus = "Paired";
        emit remoteStatusChanged();
        emit stateChanged();
        connectRemote();
    });
    QTimer::singleShot(30000, process, [process, fail] {
        if (process->state() == QProcess::NotRunning)
            fail("no Bluetooth agent");
        else
            process->kill();
    });
    agent->start("bluetoothctl", {"--agent", "NoInputNoOutput"});
#else
    Q_UNUSED(address);
    m_remoteStatus = "Bluetooth unavailable";
    emit remoteStatusChanged();
#endif
}

void VcrHardwareController::forgetRemoteDevice(const QString &address) {
#ifdef VCR_BLUETOOTH_AVAILABLE
    QProcess process;
    process.start("bluetoothctl", {"remove", address});
    process.waitForFinished(5000);
#endif
    if (m_remoteAddress.compare(address, Qt::CaseInsensitive) == 0) {
        closeRemote();
        m_remoteAddress.clear();
    }
    m_remoteStatus = "Device forgotten";
    emit remoteStatusChanged();
    emit stateChanged();
}

void VcrHardwareController::disconnectRemote() {
    closeRemote();
    m_remoteStatus = "Disconnected";
    emit remoteStatusChanged();
    emit stateChanged();
}

void VcrHardwareController::reconnectRemote() {
    discoverRemoteAddress();
    m_remoteStatus = m_remoteAddress.isEmpty() ? QStringLiteral("Ready - no paired remote") : QStringLiteral("Connecting");
    emit remoteStatusChanged();
}

void VcrHardwareController::stopAllServoSequences() {
    setPwmPulse(m_servo1Dir, m_servo1StopPulseUs);
    setPwmPulse(m_servo2Dir, 500 + (m_servo2ClosedAngle * 1900 / 180));
    m_servoSequence = ServoSequence::None;
    m_servoPhase = 0;
    renderDisplay();
    qWarning("[vcr.hardware] emergency servo stop");
}

bool VcrHardwareController::stopLoad() {
    if (m_servoSequence != ServoSequence::Load)
        return false;
    setPwmPulse(m_servo1Dir, m_servo1StopPulseUs);
    m_servoSequence = ServoSequence::None;
    renderDisplay();
    qInfo("[vcr.hardware] LOAD endstop active; servo 1 stopped");
    return true;
}

void VcrHardwareController::triggerLoad() {
    qInfo("[vcr.servo] LOAD requested servos=%d load=%d endstop=%d sequence=%d",
          m_servosAvailable ? 1 : 0, m_loadSwitchActive ? 1 : 0,
          m_loadEndstopActive ? 1 : 0, static_cast<int>(m_servoSequence));
    if (!m_servosAvailable)
        return;
    if (m_loadSwitchConsumed) {
        qInfo("[vcr.hardware] LOAD ignored: activation already handled");
        return;
    }
    if (!m_loadSwitchActive) {
        qInfo("[vcr.hardware] LOAD ignored: LOAD switch is not active");
        return;
    }
    if (m_loadEndstopActive) {
        qInfo("[vcr.hardware] LOAD ignored: LOAD_STOP is active");
        return;
    }
    if (m_servoSequence != ServoSequence::None) {
        qInfo("[vcr.hardware] LOAD ignored: another servo sequence is active");
        return;
    }

    m_loadSwitchConsumed = true;
    m_servoSequence = ServoSequence::Load;
    m_servoStartedMs = QDateTime::currentMSecsSinceEpoch();
    m_servoPhase = 0;
    if (!startServo1(m_servo1LoadPulseUs, m_servo1LoadMaxRunMs, true)) {
        m_servoSequence = ServoSequence::None;
        renderDisplay();
        return;
    }
    playEffect("load");
    emit osdRequested(QStringLiteral("LOAD"));
    renderDisplay();
}

void VcrHardwareController::triggerEject() {
    qInfo("[vcr.servo] EJECT requested servos=%d load=%d endstop=%d sequence=%d playback=%s",
          m_servosAvailable ? 1 : 0, m_loadSwitchActive ? 1 : 0,
          m_loadEndstopActive ? 1 : 0, static_cast<int>(m_servoSequence),
          qPrintable(m_playbackState));
    clearTapeLoaded();
    m_positionSeconds = 0;
    m_displayClockMode = true;
    if (!m_servosAvailable) {
        emit actionRequested("EJECT_COMPLETE");
        return;
    }
    if (!m_loadSwitchActive || !m_loadEndstopActive) {
        qInfo("[vcr.hardware] EJECT ignored: LOAD=%d LOAD_STOP=%d",
              m_loadSwitchActive ? 1 : 0, m_loadEndstopActive ? 1 : 0);
        emit actionRequested("EJECT_COMPLETE");
        return;
    }
    if (m_servoSequence != ServoSequence::None) {
        qInfo("[vcr.hardware] EJECT ignored: another servo sequence is active");
        return;
    }

    QTimer::singleShot(m_ejectSoundDelayMs, this, [this]() { playEffect("eject"); });
    m_servoSequence = ServoSequence::Eject;
    m_servoStartedMs = QDateTime::currentMSecsSinceEpoch();
    m_servoPhaseMs = m_servoStartedMs;
    m_servoPhase = 0;
    emit osdRequested(QStringLiteral("EJECT"));
    emit actionRequested("EJECT_STARTED");
    renderDisplay();
}

void VcrHardwareController::advanceServoSequence() {
    if (m_servoSequence == ServoSequence::None)
        return;

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_servoSequence == ServoSequence::Load) {
        if (!m_servoSafety || !m_servoSafety->isActive() || m_loadEndstopActive ||
            now - m_servoStartedMs >= m_servo1LoadMaxRunMs) {
            setPwmPulse(m_servo1Dir, m_servo1StopPulseUs);
            m_servoSequence = ServoSequence::None;
            emit actionRequested("LOAD_STOPPED");
            renderDisplay();
        }
        return;
    }

    if (m_servoPhase == 0 && now - m_servoStartedMs >= m_ejectStartDelayMs) {
        if (!m_loadSwitchActive || !m_loadEndstopActive) {
            qInfo("[vcr.hardware] EJECT aborted: LOAD=%d LOAD_STOP=%d",
                  m_loadSwitchActive ? 1 : 0, m_loadEndstopActive ? 1 : 0);
            m_servoSequence = ServoSequence::None;
            emit actionRequested("EJECT_COMPLETE");
            renderDisplay();
            return;
        }
        setPwmPulse(m_servo2Dir, 500 + (m_servo2OpenAngle * 1900 / 180));
        m_servoPhase = 1;
        m_servoPhaseMs = now;
    }
    if (m_servoPhase == 1 && now - m_servoPhaseMs >= m_ejectDoorDelayMs) {
        startServo1(m_servo1EjectPulseUs, m_servo1EjectMaxRunMs, false);
        m_servoPhase = 2;
        m_servoPhaseMs = now;
    }
    if (m_servoPhase == 2 && (!m_servoSafety || !m_servoSafety->isActive() ||
                              !m_loadSwitchActive || now - m_servoPhaseMs >= m_servo1EjectMaxRunMs)) {
        qInfo("[vcr.servo] EJECT motor stopping load=%d elapsed_ms=%lld limit_ms=%d",
              m_loadSwitchActive ? 1 : 0,
              static_cast<long long>(now - m_servoPhaseMs), m_servo1EjectMaxRunMs);
        setPwmPulse(m_servo1Dir, m_servo1StopPulseUs);
        m_servoPhase = 3;
        m_servoPhaseMs = now;
    }
    if (m_servoPhase == 3 && now - m_servoPhaseMs >= m_ejectDoorOpenHoldMs) {
        setPwmPulse(m_servo2Dir, 500 + (m_servo2ClosedAngle * 1900 / 180));
        m_servoSequence = ServoSequence::None;
        emit actionRequested("EJECT_COMPLETE");
        renderDisplay();
    }
}

void VcrHardwareController::initRemote() {
    if (!m_remoteConfig.value("enabled", true).toBool()) {
        m_remoteStatus = "Disabled";
        emit remoteStatusChanged();
        return;
    }
    m_remoteName = m_remoteConfig.value("name", "VCR_REMOTE").toString();
    m_remoteChannel = m_remoteConfig.value("channel", 1).toInt();
    m_remoteAvailable = true;
    m_remoteStatus = "Ready";
    emit remoteStatusChanged();
    discoverRemoteAddress();
}

void VcrHardwareController::discoverRemoteAddress() {
#ifdef VCR_BLUETOOTH_AVAILABLE
    if (m_remoteDiscoveryRunning)
        return;
    QProcess process;
    process.start("bluetoothctl", {"devices", "Paired"});
    if (!process.waitForFinished(3000))
        return;
    const QString output = QString::fromUtf8(process.readAllStandardOutput());
    for (const QString &line : output.split(QRegularExpression("\\r?\\n"))) {
        if (!line.contains(m_remoteName, Qt::CaseInsensitive))
            continue;
        const QStringList fields = line.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        if (fields.size() >= 2) {
            m_remoteAddress = fields.at(1);
            m_remoteDeviceName = fields.mid(2).join(" ").trimmed();
            m_remoteStatus = "Paired";
            emit remoteStatusChanged();
            qInfo("[vcr.remote] found %s at %s", qPrintable(m_remoteName), qPrintable(m_remoteAddress));
            connectRemote();
            return;
        }
    }
    m_remoteStatus = "Ready - no paired remote";
    emit remoteStatusChanged();
#endif
}

void VcrHardwareController::connectRemote() {
#ifdef VCR_BLUETOOTH_AVAILABLE
    if (m_remoteAddress.isEmpty() || m_remoteSocket >= 0)
        return;

    m_lastRemoteReconnectMs = QDateTime::currentMSecsSinceEpoch();
    // CLOEXEC: a child process (mpv) inheriting the socket would keep the link open after
    // closeRemote(), and the ESP32 accepts only one client.
    m_remoteSocket = ::socket(AF_BLUETOOTH, SOCK_STREAM | SOCK_CLOEXEC, BTPROTO_RFCOMM);
    if (m_remoteSocket < 0)
        return;

    ::fcntl(m_remoteSocket, F_SETFL, O_NONBLOCK);
    m_remoteConnecting = false;
    sockaddr_rc address{};
    address.rc_family = AF_BLUETOOTH;
    address.rc_channel = static_cast<uchar>(m_remoteChannel);
    str2ba(qPrintable(m_remoteAddress), &address.rc_bdaddr);

    if (::connect(m_remoteSocket, reinterpret_cast<sockaddr *>(&address), sizeof(address)) < 0) {
        if (errno == EINPROGRESS || errno == EAGAIN || errno == EINTR) {
            m_remoteConnecting = true;
            watchRemoteSocket(true);
            m_remoteStatus = "Connecting";
            emit remoteStatusChanged();
        } else {
            ::close(m_remoteSocket);
            m_remoteSocket = -1;
            m_remoteConnecting = false;
            m_remoteStatus = "Disconnected / retrying";
            emit remoteStatusChanged();
        }
    } else {
        watchRemoteSocket(false);
        requestRawMode();
        m_remoteStatus = "Connected";
        emit remoteStatusChanged();
    }
#else
    Q_UNUSED(m_remoteChannel);
#endif
}

// Deliver remote input as soon as it arrives; the one-second poll is far too slow for the
// encoder and only handles reconnects and status. A finished handshake reports as writable.
void VcrHardwareController::watchRemoteSocket(bool connecting) {
    unwatchRemoteSocket();
    m_remoteNotifier = new QSocketNotifier(
        m_remoteSocket, connecting ? QSocketNotifier::Write : QSocketNotifier::Read, this);
    connect(m_remoteNotifier, &QSocketNotifier::activated,
            this, &VcrHardwareController::readRemoteSocket);
}

// Must run before the socket is closed. May be called from the notifier's own signal.
void VcrHardwareController::unwatchRemoteSocket() {
    if (!m_remoteNotifier)
        return;
    m_remoteNotifier->setEnabled(false);
    m_remoteNotifier->deleteLater();
    m_remoteNotifier = nullptr;
}

// Sent after every connect: the remote starts in step mode, which only knows fixed seek steps
// and no releases. Firmware without raw mode ignores this and stays there.
void VcrHardwareController::requestRawMode() {
#ifdef VCR_BLUETOOTH_AVAILABLE
    m_remoteRaw = m_remoteHold = false;
    m_lastRemoteRxMs = QDateTime::currentMSecsSinceEpoch();
    const QByteArray command = "MODE:RAW\n";
    if (::send(m_remoteSocket, command.constData(), command.size(), MSG_NOSIGNAL) != command.size())
        qWarning("[vcr.remote] could not set encoder mode: %s", std::strerror(errno));
#endif
}

void VcrHardwareController::handleEncoderTicks(int ticks) {
    constexpr double kTicksPerStep = 100.0;
    constexpr double kRateWindowMs = 150.0;
    constexpr int kSeekIntervalMs = 80;      // bundle seeks, mpv cannot keep up with every report
    constexpr qint64 kForgetMs = 1000;       // a started step expires when turning pauses

    const QVariantMap encoder = m_remoteConfig.value("encoder").toMap();
    const double steps = (encoder.value("inverted", false).toBool() ? -ticks : ticks) / kTicksPerStep;
    const bool seeking = m_playbackQuery && m_playbackQuery();
    if (!seeking && encoderCaptured()) {
        m_encoderSteps = 0;
        recordActivity();
        emit encoderMoved(steps);
        return;
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 elapsed = now - m_lastEncoderMs;
    m_lastEncoderMs = now;
    if (seeking != m_encoderSeeking || elapsed < 0 || elapsed > kForgetMs) {
        m_encoderSeeking = seeking;
        m_encoderSteps = m_encoderRate = 0;
    }
    m_encoderRate = m_encoderRate * std::exp(-qMax<qint64>(0, elapsed) / kRateWindowMs)
                    + steps * 1000.0 / kRateWindowMs;

    m_encoderSteps += steps * encoder.value(seeking ? "video_sensitivity" : "menu_sensitivity", 100).toInt() / 100.0;
    // The margin keeps rounding errors in the sum from swallowing a step.
    const int whole = static_cast<int>(m_encoderSteps + std::copysign(1e-6, m_encoderSteps));
    if (whole == 0)
        return;    // sensor jitter must not count as activity
    m_encoderSteps -= whole;
    recordActivity();
    if (!seeking) {
        emit encoderScrolled(whole);
        return;
    }

    // The fast distance is per ten steps. Turning faster never seeks less than turning slowly.
    const double slow = encoder.value("slow_seek_seconds", 1).toDouble();
    const double fast = encoder.value("fast_seek_seconds", 10).toDouble() / 10.0;
    const bool isFast = std::abs(m_encoderRate) >= encoder.value("fast_trigger_steps", 10).toInt();
    m_pendingSeek += whole * (isFast ? qMax(slow, fast) : slow);
    if (!m_seekTimer.isActive()) {
        m_seekTimer.setInterval(kSeekIntervalMs);
        flushEncoderSeek();
    }
}

// Seeks at once on the first step, then at most once per interval while turning continues.
void VcrHardwareController::flushEncoderSeek() {
    const double seconds = m_pendingSeek;
    m_pendingSeek = 0;
    if (seconds == 0) {
        m_seekTimer.stop();
        return;
    }
    m_seekTimer.start();
    emit encoderSeeked(seconds);
}

void VcrHardwareController::releaseRemoteCommand(const QString &command) {
    const QString action = m_heldRemoteCommands.take(command);
    if (!action.isEmpty())
        emit actionReleased(action);
}

void VcrHardwareController::releaseAllRemoteCommands() {
    const QStringList held = m_heldRemoteCommands.keys();
    for (const QString &command : held)
        releaseRemoteCommand(command);
}

void VcrHardwareController::readRemoteSocket() {
#ifdef VCR_BLUETOOTH_AVAILABLE
    if (m_remoteSocket < 0)
        return;

    if (m_remoteConnecting) {
        // SO_ERROR is also 0 while the handshake is pending; wait until poll reports a result.
        pollfd state{m_remoteSocket, POLLOUT, 0};
        if (::poll(&state, 1, 0) <= 0)
            return;

        int socketError = 0;
        socklen_t errorSize = sizeof(socketError);
        if (::getsockopt(m_remoteSocket, SOL_SOCKET, SO_ERROR, &socketError, &errorSize) < 0)
            socketError = errno;
        if (socketError == 0 && (state.revents & (POLLERR | POLLHUP | POLLNVAL)))
            socketError = ECONNRESET;
        if (socketError != 0) {
            qWarning("[vcr.remote] connect to %s channel %d failed: %s",
                     qPrintable(m_remoteAddress), m_remoteChannel, std::strerror(socketError));
            closeRemote();
            m_remoteStatus = "Disconnected / retrying";
            emit remoteStatusChanged();
            return;
        }
        m_remoteConnecting = false;
        watchRemoteSocket(false);
        requestRawMode();
        qInfo("[vcr.remote] connected to %s", qPrintable(m_remoteAddress));
        m_remoteStatus = "Connected";
        emit remoteStatusChanged();
    }

    char buffer[512];
    const ssize_t count = ::recv(m_remoteSocket, buffer, sizeof(buffer) - 1, 0);
    if (count > 0) {
        buffer[count] = '\0';
        m_lastRemoteRxMs = QDateTime::currentMSecsSinceEpoch();
        m_remoteRxBuffer += QString::fromUtf8(buffer);
        m_remoteRxBuffer.replace("\r", "\n");

        while (m_remoteRxBuffer.contains('\n')) {
            const int pos = m_remoteRxBuffer.indexOf('\n');
            QString event = m_remoteRxBuffer.left(pos).trimmed().toUpper();
            m_remoteRxBuffer.remove(0, pos + 1);
            if (event.isEmpty() || event == "HEARTBEAT")
                continue;
            if (event.startsWith("ENC:")) {   // up to 80 per second, so not logged
                bool ok = false;
                const int ticks = event.mid(4).toInt(&ok);
                m_remoteRaw = true;
                if (ok)
                    handleEncoderTicks(ticks);
                continue;
            }
            qInfo("[vcr.remote] event=%s", qPrintable(event));
            if (event.startsWith("CAPS:")) {
                const QStringList caps = event.mid(5).split(',');
                m_remoteRaw = caps.contains("RAW");
                m_remoteHold = caps.contains("HOLD");
                continue;
            }
            recordActivity();
            if (event.startsWith("RELEASE:")) {
                releaseRemoteCommand(event.mid(8));
                continue;
            }

            const QString command = event;
            // In raw mode SEEK comes only from the two +10/-10 buttons, so they can be mapped.
            const bool seekButton = m_remoteRaw && event.startsWith("SEEK:");
            if (event.startsWith("SEEK:")
                    && !(seekButton && m_remoteConfig.value("buttons").toMap().contains(event))) {
                const QString sign = event.mid(5, 1);
                bool ok = false;
                const int received = event.mid(6).trimmed().toInt(&ok);
                if (ok) {
                    QVariantMap encoder = m_remoteConfig.value("encoder").toMap();
                    const int slow = encoder.value("slow_seek_seconds", 1).toInt();
                    const int fast = seekButton ? 10 : encoder.value("fast_seek_seconds", 10).toInt();
                    const bool inverted = !seekButton && encoder.value("inverted", false).toBool();
                    // Without raw mode the firmware sends 1 for slow and 10 for fast turning.
                    const bool isFast = qAbs(received) >= 10;
                    const int direction = ((sign == "-") != inverted) ? -1 : 1;
                    emit encoderTurned(direction, isFast, isFast ? fast : slow);
                }
                continue;
            } else {
                QVariantMap buttons = m_remoteConfig.value("buttons").toMap();
                if (buttons.contains(event)) {
                    event = buttons.value(event).toString().trimmed().toUpper();
                    if (event.isEmpty() || event == "NONE")
                        continue;
                }
                if (event == "PLAY") event = "PLAY_PAUSE";
                if (event == "CHAPTER_NEXT") event = "NEXT";
                if (event == "CHAPTER_PREV") event = "PREV";
                if (event == "OK") event = "SELECT";
            }
            if (!event.isEmpty()) {
                // InputManager treats a button as held, and repeats directions, until the
                // release. Older firmware never sends one, so release at once there.
                releaseRemoteCommand(command);
                if (m_remoteHold)
                    m_heldRemoteCommands.insert(command, event);
                emit actionRequested(event);
                if (!m_remoteHold)
                    emit actionReleased(event);
            }
        }
    } else if (count == 0) {
        qWarning("[vcr.remote] connection closed by remote");
        closeRemote();
    } else if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
        qWarning("[vcr.remote] connection lost: %s", std::strerror(errno));
        closeRemote();
    }
#endif
}

void VcrHardwareController::closeRemote() {
#ifdef VCR_BLUETOOTH_AVAILABLE
    unwatchRemoteSocket();
    if (m_remoteSocket >= 0) {
        ::close(m_remoteSocket);
        m_remoteSocket = -1;
    }
    m_remoteConnecting = false;
    m_remoteRxBuffer.clear();
#endif
    releaseAllRemoteCommands();
    m_remoteStatus = m_remoteAddress.isEmpty() ? QStringLiteral("Disconnected") : QStringLiteral("Disconnected / reconnecting");
    emit remoteStatusChanged();
}

void VcrHardwareController::pollRemote() {
    if (!m_remoteAvailable || m_remotePairing)
        return;
#ifdef VCR_BLUETOOTH_AVAILABLE
    if (m_remoteAddress.isEmpty()) {
        if (!m_remoteDiscoveryRunning)
            discoverRemoteAddress();
        return;
    }
    if (m_remoteConnecting) {
        readRemoteSocket();
    } else if (m_remoteSocket < 0) {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (now - m_lastRemoteReconnectMs >= 15000) {
            connectRemote();
        }
    } else {
        readRemoteSocket();
        // The remote sends a heartbeat every 5 s. Without one it is gone, but Bluetooth takes
        // up to 20 s to notice; do not keep a held button active that long.
        if (!m_heldRemoteCommands.isEmpty()
                && QDateTime::currentMSecsSinceEpoch() - m_lastRemoteRxMs > 7000)
            releaseAllRemoteCommands();
        // A finished scan leaves its own status text behind while the link is still up.
        if (m_remoteSocket >= 0 && !m_remoteDiscoveryRunning && m_remoteStatus != "Connected") {
            m_remoteStatus = "Connected";
            emit remoteStatusChanged();
        }
    }
#else
    Q_UNUSED(m_lastRemoteReconnectMs);
#endif
}
