#include "RetroSound.h"

#include <QElapsedTimer>
#include <QProcess>
#include <QStandardPaths>
#include <QtDebug>
#include <algorithm>
#include <cmath>
#include <vector>

#ifdef Q_OS_LINUX
#include <fcntl.h>
#include <unistd.h>
#endif

namespace {
constexpr int kRate = 48000;
constexpr int kBlockFrames = 480;       // 10 ms
constexpr size_t kMaxVoices = 8;
constexpr double kMasterGain = 0.35;    // leaves room for several voices
constexpr qint64 kRetryMs = 1000;

enum class Wave { Square, Pulse, Triangle, Noise };

struct Note {
    Wave wave;
    double startHz, endHz, volume;
    int frames;
};

struct Voice {
    std::vector<Note> notes;
    size_t note = 0;
    int frame = 0;
    double phase = 0;
    quint32 noise = 0x7fff;

    bool done() const { return note >= notes.size(); }

    double next() {
        const Note &n = notes[note];
        const double progress = double(frame) / n.frames;
        phase += n.startHz * std::pow(n.endHz / n.startHz, progress) / kRate;
        while (phase >= 1) {
            phase -= 1;
            noise = (noise >> 1) ^ (noise & 1 ? 0x6000u : 0u);   // 15-bit shift register
        }
        double sample = 0;
        switch (n.wave) {
        case Wave::Square:   sample = phase < 0.5 ? 1 : -1; break;
        case Wave::Pulse:    sample = phase < 0.25 ? 1 : -1; break;
        case Wave::Triangle: sample = 4 * std::abs(phase - 0.5) - 1; break;
        case Wave::Noise:    sample = noise & 1 ? 1 : -1; break;
        }
        // Fade out over the note, with short ramps against clicks.
        constexpr double kRamp = kRate * 0.002;
        const double envelope = n.volume * (1 - 0.7 * progress)
                                * qMin(1.0, qMin(frame, n.frames - frame) / kRamp);
        if (++frame >= n.frames) {
            frame = 0;
            ++note;
        }
        return sample * envelope;
    }
};

std::vector<Note> parseNotes(const QVariantList &list, double volume) {
    std::vector<Note> notes;
    for (const QVariant &entry : list) {
        const QVariantList v = entry.toList();
        if (v.size() != 5)
            continue;
        const QString wave = v[0].toString();
        notes.push_back({wave == "pulse" ? Wave::Pulse : wave == "triangle" ? Wave::Triangle
                             : wave == "noise" ? Wave::Noise : Wave::Square,
                         qBound(20.0, v[1].toDouble(), 20000.0), qBound(20.0, v[2].toDouble(), 20000.0),
                         qBound(0.0, v[4].toDouble(), 1.0) * qBound(0.0, volume, 1.0),
                         qBound(1, v[3].toInt(), 3000) * kRate / 1000});
    }
    return notes;
}
}

// Lives in the audio thread.
class RetroSound::Worker : public QObject {
public:
    void open(const QString &device) {
        if (device != m_device)
            stop();
        m_device = device;
        m_open = true;
        m_retry.invalidate();
        start();
    }

    void close() {
        m_open = false;
        stop();
    }

    void stop() {
        m_voices.clear();
        if (!m_process)
            return;
        QProcess *process = m_process;
        m_process = nullptr;
        process->disconnect(this);
        process->kill();                // drops what is still buffered
        process->waitForFinished(500);
        process->deleteLater();
    }

    void play(std::vector<Note> notes) {
        if (!m_open || notes.empty())
            return;
        start();
        if (!m_process)
            return;
        if (m_voices.size() >= kMaxVoices)
            m_voices.erase(m_voices.begin());
        Voice voice;
        voice.notes = std::move(notes);
        m_voices.push_back(std::move(voice));
    }

private:
    void start() {
#ifdef Q_OS_LINUX
        // The card is busy while a tape effect plays; try again with a later sound.
        if (m_process || (m_retry.isValid() && m_retry.elapsed() < kRetryMs))
            return;
        m_retry.start();
        const QString aplay = QStandardPaths::findExecutable("aplay");
        if (aplay.isEmpty())
            return;

        m_process = new QProcess(this);
        m_process->setStandardOutputFile(QProcess::nullDevice());
        m_process->setStandardErrorFile(QProcess::nullDevice());
        // A full pipe paces the mixer. The default size would hold a third of a second.
        m_process->setChildProcessModifier([] { ::fcntl(STDIN_FILENO, F_SETPIPE_SZ, 4096); });
        connect(m_process, &QProcess::started, this, [this] { feed(); });
        connect(m_process, &QProcess::bytesWritten, this, [this] { feed(); });
        const auto lost = [this] {
            if (!m_process)
                return;
            if (!m_warned)
                qWarning("[games.sound] cannot play on %s", qPrintable(m_device));
            m_warned = true;
            stop();
        };
        connect(m_process, &QProcess::finished, this, lost);
        connect(m_process, &QProcess::errorOccurred, this, lost, Qt::QueuedConnection);
        m_process->start(aplay, {"-q", "-D", m_device, "-t", "raw", "-f", "S16_LE",
                                 "-r", QString::number(kRate), "-c", "2",
                                 "--buffer-time=40000", "--period-time=10000", "-"});
#endif
    }

    void feed() {
        if (m_process && m_process->bytesToWrite() == 0)
            m_process->write(render());
    }

    QByteArray render() {
        QByteArray block(kBlockFrames * 4, Qt::Uninitialized);
        auto *out = reinterpret_cast<qint16 *>(block.data());
        for (int i = 0; i < kBlockFrames; ++i) {
            double sum = 0;
            for (Voice &voice : m_voices) {
                if (!voice.done())
                    sum += voice.next();
            }
            const auto sample = static_cast<qint16>(std::tanh(sum * kMasterGain) * 32000);
            *out++ = sample;
            *out++ = sample;
        }
        m_voices.erase(std::remove_if(m_voices.begin(), m_voices.end(),
                                      [](const Voice &voice) { return voice.done(); }),
                       m_voices.end());
        return block;
    }

    QString m_device;
    bool m_open = false;
    bool m_warned = false;
    QProcess *m_process = nullptr;
    QElapsedTimer m_retry;
    std::vector<Voice> m_voices;
};

RetroSound::RetroSound(QObject *parent)
    : QObject(parent), m_worker(new Worker) {
    m_thread.setObjectName("games.sound");
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    m_thread.start(QThread::HighPriority);
}

RetroSound::~RetroSound() {
    QMetaObject::invokeMethod(m_worker, [worker = m_worker] { worker->close(); }, Qt::BlockingQueuedConnection);
    m_thread.quit();
    m_thread.wait();
}

void RetroSound::open(const QString &device) {
    QMetaObject::invokeMethod(m_worker, [worker = m_worker, device] { worker->open(device); });
}

void RetroSound::suspend() {
    QMetaObject::invokeMethod(m_worker, [worker = m_worker] { worker->stop(); }, Qt::BlockingQueuedConnection);
}

void RetroSound::close() {
    QMetaObject::invokeMethod(m_worker, [worker = m_worker] { worker->close(); });
}

void RetroSound::play(const QVariantList &notes, double volume) {
    if (volume <= 0)
        return;
    QMetaObject::invokeMethod(m_worker, [worker = m_worker, parsed = parseNotes(notes, volume)] {
        worker->play(parsed);
    });
}
