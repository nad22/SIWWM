#pragma once

#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QVariantMap>
#include <QString>
#include <QHash>

#include <functional>
#include <memory>
#include <vector>

class QProcess;
class QSocketNotifier;
class RetroSound;

class VcrHardwareController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY stateChanged)
    Q_PROPERTY(bool buttonsAvailable READ buttonsAvailable NOTIFY stateChanged)
    Q_PROPERTY(bool displayAvailable READ displayAvailable NOTIFY stateChanged)
    Q_PROPERTY(bool servosAvailable READ servosAvailable NOTIFY stateChanged)
    Q_PROPERTY(bool remoteAvailable READ remoteAvailable NOTIFY stateChanged)
    Q_PROPERTY(QString remoteStatus READ remoteStatus NOTIFY remoteStatusChanged)
    Q_PROPERTY(bool loadSwitchActive READ loadSwitchActive NOTIFY stateChanged)
    Q_PROPERTY(bool loadEndstopActive READ loadEndstopActive NOTIFY stateChanged)
    Q_PROPERTY(bool tapeLoaded READ tapeLoaded NOTIFY stateChanged)
    Q_PROPERTY(QString tapeLoadedName READ tapeLoadedName NOTIFY stateChanged)

public:
    struct ButtonMapping {
        QString name;
        int pin = -1;
        QString event;
        int debounceMs = 50;
        bool lastRaw = true;
        bool stable = true;
        bool activeLow = true;
        qint64 lastChangeMs = 0;
    };

    explicit VcrHardwareController(const QString &appRoot,
                                   const QString &dataRoot,
                                   QObject *parent = nullptr);
    ~VcrHardwareController() override;

    bool available() const { return m_buttonsAvailable || m_displayAvailable || m_servosAvailable || m_remoteAvailable; }
    bool buttonsAvailable() const { return m_buttonsAvailable; }
    bool displayAvailable() const { return m_displayAvailable; }
    bool servosAvailable() const { return m_servosAvailable; }
    bool remoteAvailable() const { return m_remoteAvailable; }
    QString remoteStatus() const { return m_remoteStatus; }
    bool loadSwitchActive() const { return m_loadSwitchActive; }
    bool loadEndstopActive() const { return m_loadEndstopActive; }
    bool tapeLoaded() const { return m_tapeLoaded; }
    QString tapeLoadedName() const { return m_tapeLoadedName; }
    void recordActivity();

    Q_INVOKABLE void setPlaybackState(const QString &state,
                                      int positionSeconds,
                                      int durationSeconds,
                                      const QString &title,
                                      bool showTracking = true,
                                      bool tvMode = false);
    Q_INVOKABLE void setTapeLoaded(const QString &name);
    void setTvChannel(const QString &text);
    Q_INVOKABLE void clearTapeLoaded();
    Q_INVOKABLE void playEffect(const QString &event);
    void setShuttleDirection(int direction);
    void setPlaybackPaused(bool paused);
    Q_INVOKABLE void toggleDisplayClock();
    Q_INVOKABLE void stopAllServoSequences();
    Q_INVOKABLE void triggerLoad();
    Q_INVOKABLE bool stopLoad();
    Q_INVOKABLE void triggerEject();
    Q_INVOKABLE QVariantMap getServoSettings() const;
    Q_INVOKABLE bool setServoSetting(const QString &key, double value);
    Q_INVOKABLE QVariantMap getDisplaySettings() const;
    Q_INVOKABLE bool setDisplaySetting(const QString &key, double value);
    Q_INVOKABLE bool setClockMode(const QString &mode);
    Q_INVOKABLE bool setManualClock(int hour, int minute, int second = 0);
    Q_INVOKABLE QVariantMap getRemoteSettings() const;
    Q_INVOKABLE bool setRemoteSetting(const QString &key, const QString &value);
    Q_INVOKABLE bool setRemoteNumericSetting(const QString &key, double value);
    Q_INVOKABLE bool setRemoteButtonMapping(const QString &command, const QString &action);
    Q_INVOKABLE QVariantList getRemoteDevices();
    Q_INVOKABLE void startRemoteDiscovery();
    Q_INVOKABLE void pairRemoteDevice(const QString &address);
    Q_INVOKABLE void forgetRemoteDevice(const QString &address);
    Q_INVOKABLE void disconnectRemote();
    Q_INVOKABLE void reconnectRemote();
    // A view that handles the encoder itself (e.g. a game) captures it: turning then arrives
    // as encoderMoved instead of scrolling. Capture ends when the owner is destroyed.
    Q_INVOKABLE void captureEncoder(QObject *owner) { m_encoderOwner = owner; }
    // Game sounds on the internal speaker, see RetroSound. The speaker is reserved until the
    // owner is destroyed; tape sounds interrupt it. volume is 0 to 1.
    Q_INVOKABLE void openGameSound(QObject *owner);
    Q_INVOKABLE void playGameSound(const QVariantList &notes, double volume);
    void suspendGameSound();
    bool encoderCaptured() const { return !m_encoderOwner.isNull(); }
    // Tells whether a video is running, which decides what the encoder does.
    void setPlaybackQuery(std::function<bool()> query) { m_playbackQuery = std::move(query); }

signals:
    void stateChanged();
    void actionRequested(const QString &action);
    void actionReleased(const QString &action);
    // Encoder movement, already scaled by the menu or video sensitivity.
    void encoderScrolled(int rows);
    void encoderSeeked(double seconds);
    // Fine movement while the encoder is captured, in fractions of a normal step.
    void encoderMoved(double steps);
    // The remote's +10/-10 buttons, and the encoder of remote firmware without raw mode.
    // direction is +1 or -1.
    void encoderTurned(int direction, bool fast, int seconds);
    void osdRequested(const QString &text);
    void remoteStatusChanged();

private slots:
    void pollHardware();
    void pollRemote();
    void advanceServoSequence();
    void updateDisplayMaintenance();

private:
    void loadConfig();
    void initButtons();
    void initDisplay();
    void initServos();
    void initRemote();

    bool readSysfsValue(const QString &path, QString &value) const;
    bool readGpiodValue(int bcmPin, QString &value) const;
    bool writeSysfsValue(const QString &path, const QString &value) const;
    bool exportGpio(int pin);
    int resolveGpioPin(int bcmPin) const;

    bool applyPullUp(int bcmPin);
    QString findGpioChip();
    bool initPwmChannel(const QString &chipDir,
                        int channel,
                        int periodNs,
                        QString &channelDir);
    bool preparePwmChannel(const QString &chip, int channel);
    bool setPwmPulse(const QString &channelDir, int pulseUs);
    bool startServo1(int pulseUs, int maxRunMs, bool loading);
    void applyDisplayBrightness(int value);
    QString getNtpStatus() const;
    bool saveHardwareConfig();

    void renderDisplay();
    void clearDisplayBuffer();
    void drawText(int x, int y, const QString &text);
    void setPixel(int x, int y, bool on = true);
    void drawRect(int x, int y, int w, int h, bool on = true);
    void drawFillRect(int x, int y, int w, int h, bool on = true);
    void drawDigit7(int x, int y, QChar digit, int width = 12, int height = 22, int thickness = 2);
    void drawColon(int x, int y);
    void drawTransport(int x, int y);
    void drawCassette(int x, int y);
    void drawMeter(int x, int y, double level, double &peak, int &peakHold);
    void flushDisplay();

    void discoverRemoteAddress();
    void connectRemote();
    void readRemoteSocket();
    void closeRemote();
    void watchRemoteSocket(bool connecting);
    void unwatchRemoteSocket();
    void requestRawMode();
    void handleEncoderTicks(int ticks);
    void flushEncoderSeek();
    void releaseRemoteCommand(const QString &command);
    void releaseAllRemoteCommands();

    QString m_appRoot;
    QString m_dataRoot;
    QVariantMap m_buttonsConfig;
    QVariantMap m_displayConfig;
    QVariantMap m_servosConfig;
    QVariantMap m_remoteConfig;
    QVariantMap m_soundsConfig;
    bool m_soundsEnabled = true;
    int m_soundsVolume = 100;
    int m_ejectSoundDelayMs = 0;
    QString m_soundsDevice = "plughw:CARD=sndrpihifiberry,DEV=0";
    void stopEffect();
    QProcess *m_soundProcess = nullptr;
    QString m_soundEffect;       // running effect, empty when silent
    RetroSound *m_gameSound = nullptr;
    QPointer<QObject> m_gameSoundOwner;

    QTimer m_pollTimer;
    QTimer m_remoteTimer;
    bool m_remoteDiscoveryRunning = false;
    QTimer m_remoteDiscoveryTimer;
    QProcess *m_remoteDiscoveryProcess = nullptr;
    QVariantList m_discoveredRemoteDevices;
    QTimer m_servoTimer;
    QTimer m_displayTimer;

    std::vector<ButtonMapping> m_buttons;
    bool m_buttonsAvailable = false;

    struct DisplayIoState;
    std::shared_ptr<DisplayIoState> m_displayIo;
    int m_i2cAddress = 0x3C;
    bool m_displayAvailable = false;
    bool m_displayStallLogged = false;
    std::vector<unsigned char> m_displayBuffer;
    int m_displayBrightness = 207;
    int m_displayDimBrightness = 8;
    int m_displayDimTimeoutMin = 0;
    int m_displayPixelShiftPx = 1;
    bool m_clockShowSeconds = true;
    bool m_clockColonBlink = true;
    QString m_clockMode = "manual";
    qint64 m_manualClockOriginMs = 0;
    int m_manualClockStartSeconds = 0;
    int m_displayPixelShiftOffset = 0;
    int m_displayPixelShiftStep = 0;
    bool m_displayDimmed = false;
    bool m_displayClockMode = true;
    void openGpioRegisters();
    bool readGpioRegister(int bcmPin) const;
    const volatile quint32 *m_gpioRegisters = nullptr;
    bool m_tapeLoaded = false;
    bool m_playbackPaused = false;
    int m_shuttleDirection = 0;
    QString m_tapeLoadedName;
    QString m_tvChannel;
    qint64 m_lastDisplayActivityMs = 0;
    qint64 m_trackingUntilMs = 0;
    qint64 m_nextPixelShiftMs = 0;

    bool m_servosAvailable = false;
    struct ServoSafetyMonitor;
    std::unique_ptr<ServoSafetyMonitor> m_servoSafety;
    QString m_gpioChipName = "gpiochip0";
    QString m_servo1Dir;
    QString m_servo2Dir;
    int m_servoPeriodNs = 20000000;
    int m_servo1StopPulseUs = 1480;
    int m_servo1EjectPulseUs = 1520;
    int m_servo1LoadPulseUs = 1440;
    int m_servo2ClosedAngle = 170;
    int m_servo2OpenAngle = 10;
    int m_servo1EjectMaxRunMs = 1500;
    int m_servo1LoadMaxRunMs = 10000;
    int m_ejectStartDelayMs = 1000;
    int m_ejectDoorDelayMs = 500;
    int m_ejectDoorOpenHoldMs = 1500;

    enum class ServoSequence { None, Load, Eject };
    ServoSequence m_servoSequence = ServoSequence::None;
    qint64 m_servoStartedMs = 0;
    qint64 m_servoPhaseMs = 0;
    int m_servoPhase = 0;

    bool m_loadSwitchActive = false;
    bool m_loadSwitchConsumed = false;
    bool m_loadEndstopActive = false;
    int m_loadPin = 6;
    int m_loadEndstopPin = 0;

    bool m_remoteAvailable = false;
    QString m_remoteName = "VCR_REMOTE";
    QString m_remoteDeviceName;
    QString m_remoteAddress;
    int m_remoteChannel = 1;
    QString m_remoteStatus = "Checking";
    int m_remoteSocket = -1;
    QSocketNotifier *m_remoteNotifier = nullptr;
    bool m_remoteConnecting = false;
    bool m_remotePairing = false;
    bool m_remoteRaw = false;    // remote reports fine encoder movement
    bool m_remoteHold = false;   // remote reports button releases
    qint64 m_lastRemoteRxMs = 0;
    QHash<QString, QString> m_heldRemoteCommands;   // command -> action it triggered
    QPointer<QObject> m_encoderOwner;
    std::function<bool()> m_playbackQuery;
    double m_encoderSteps = 0;   // turned but not yet acted on
    double m_encoderRate = 0;    // smoothed steps per second
    qint64 m_lastEncoderMs = 0;
    bool m_encoderSeeking = false;
    double m_pendingSeek = 0;
    QTimer m_seekTimer;
    QString m_remoteRxBuffer;
    qint64 m_lastRemoteReconnectMs = 0;

    QString m_playbackState = "STOP";
    bool m_tvMode = false;
    int m_positionSeconds = 0;
    int m_durationSeconds = 0;
    QString m_title = "SIWWM";
    double m_vuLeft = 0.0;
    double m_vuRight = 0.0;
    double m_peakLeft = 0.0;
    double m_peakRight = 0.0;
    int m_peakHoldLeft = 0;
    int m_peakHoldRight = 0;
    qint64 m_displayTick = 0;
};
