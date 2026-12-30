#pragma once
#include <QObject>
#include <QString>
#include <QThread>
#include <QVariantList>

// Small synthesizer for game sounds on the internal speaker. The sound card accepts one
// client, so the stream is kept open only between open() and close(). It mixes and plays in
// its own thread; short sounds overlap and start within a few hundredths of a second.
// Does nothing outside Linux.
class RetroSound : public QObject {
    Q_OBJECT
public:
    explicit RetroSound(QObject *parent = nullptr);
    ~RetroSound() override;

    void open(const QString &device);
    // Returns once the sound card is free. The next play() opens the stream again.
    void suspend();
    void close();

    // A sound is a sequence of notes [wave, startHz, endHz, milliseconds, volume]; wave is
    // "square", "pulse", "triangle" or "noise", both volumes are 0 to 1.
    void play(const QVariantList &notes, double volume);

private:
    class Worker;
    QThread m_thread;
    Worker *m_worker;
};
