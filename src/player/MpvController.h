#pragma once
#include <QObject>
#include <QProcess>
#include <QLocalSocket>
#include <QElapsedTimer>
#include <QTimer>
#include <QJsonArray>
#include <QStringList>

class AppCore;
class DisplayHandoff;

class MpvController : public QObject {
    Q_OBJECT
    Q_PROPERTY(int position    READ position    NOTIFY positionChanged)
    Q_PROPERTY(int duration    READ duration    NOTIFY durationChanged)
    Q_PROPERTY(int playlistPos READ playlistPos NOTIFY playlistPosChanged)

public:
    explicit MpvController(const QString &appRoot, const QString &dataRoot,
                           AppCore *appCore = nullptr,
                           DisplayHandoff *handoff = nullptr,
                           QObject *parent = nullptr);
    ~MpvController() override;

    int position()    const { return m_position;    }
    int duration()    const { return m_duration;    }
    int playlistPos() const { return m_playlistPos; }
    Q_INVOKABLE bool isTvMode() const { return m_tvMode; }
    Q_INVOKABLE QString socketPath() const { return m_socketPath; }
    bool isPaused() const { return m_paused; }
    bool isDvdMenuMode() const { return m_dvdMenuMode; }

    // oscMode "tv" starts mpv idle, without a url: the TV simulator then decides what plays.
    Q_INVOKABLE void loadAndPlay(const QString &url, float startSeconds,
                                  int audioTrack, int subTrack,
                                  const QStringList &subFiles = {},
                                  const QStringList &subLangs = {},
                                  bool loop = false,
                                  int playlistStart = -1,
                                  float transcodeOffsetSec = 0.0f,
                                  const QString &plexToken = {},
                                  bool muteAudio = false,
                                  const QString &oscMode = {},
                                  bool shuffle = false,
                                  const QStringList &subTitles = {},
                                  float imageDurationSec = 0.0f,
                                  bool imageContent = false,
                                  const QStringList &extraArgs = {},
                                  const QString &jellyfinToken = {},
                                  const QStringList &extraUrls = {},
                                  // Now-playing title for the OSC, aligned with
                                  // [url] + extraUrls. "\n" splits a two-line title
                                  // (e.g. "SHOW\nS1E2 - EPISODE"); an empty entry or
                                  // a missing list falls back to mpv's media-title.
                                  const QStringList &titles = {});
    Q_INVOKABLE void stop();
    Q_INVOKABLE void seekTo(int positionMs);
    Q_INVOKABLE void seekRelative(double seconds);
    // Relative seek that also shows the position menu, for the remote's rotary encoder.
    void seekStep(double seconds);
    Q_INVOKABLE void changeChapter(int direction);
    // Spool at baseSpeed film-seconds per second; pressing the same direction again adds stepSpeed.
    Q_INVOKABLE void shuttle(int direction, double baseSpeed, double stepSpeed);
    Q_INVOKABLE void stopShuttle();
    // The button behind shuttle() was let go. After a long press playback resumes, after a
    // short one spooling continues.
    void releaseShuttleButton();
    Q_INVOKABLE void showTransport(const QString &text);
    void showVcrStatus(const QString &text);
    bool shuttling() const { return m_shuttleDir != 0; }
    Q_INVOKABLE void sendKey(const QString &key);
    Q_INVOKABLE bool replayStoppedTape();
    Q_INVOKABLE void clearTape();
    Q_INVOKABLE bool tapeLoaded() const { return m_tapeLaunchLoaded; }
    Q_INVOKABLE bool playbackActive() const { return m_playbackActive; }
    Q_INVOKABLE void showOsdSkipPrompt();
    Q_INVOKABLE void clearOsdPrompt();

    // True only on devices whose smooth-playback decode path can't crop/zoom (the
    // Pi 3 DRM-overlay path). Settings uses this to show the "Smooth Playback"
    // toggle only where the smoothness-vs-crop trade-off actually exists.
    Q_INVOKABLE bool hasSmoothPlaybackTradeoff() const;

    // Which display fullscreen playback should open on, matching the UI's
    // app-level "display_index" (index into QGuiApplication::screens(), plus
    // that screen's QScreen::name()). main.cpp calls this once at startup;
    // index 0 (the default) adds no mpv args at all. Desktop launches only —
    // the headless VT-handoff path is unaffected.
    void setTargetDisplay(int index, const QString &screenName);

signals:
    void positionChanged(int ms);
    void durationChanged(int ms);
    void playlistPosChanged(int pos);
    // Emitted exactly once when mpv exits, with the reason it ended:
    //   "eof"     — file played to its natural end. (What a module does with this
    //               is its own concern.  as an example: Plex may autoplay the next episode)
    //   "stopped" — user quit/stopped before the end (also the safe default for a
    //               crash/kill with no end-file event).
    //   "failed"  — mpv exited with an error (code 2 — file could not be played;
    //               Up to the module as to when/how to use; for example Plex retries when transcoding).
    // A single signal (rather than one per reason) is deliberate: a Player view
    // connects one handler and branches on `reason`, so it can never silently drop
    // a case the way an unhandled per-reason signal would.
    void playbackEnded(int finalPositionMs, int finalDurationMs, const QString &reason);

    void skipRequested();
    // The OSC's SUBTITLE button when the sub is burned into the stream and mpv
    // has nothing to cycle (see `sub-cycle` in scripts/mpv-osc.lua). The module
    // owns the change — typically stop, re-request the stream, relaunch.
    void subtitleCycleRequested();
    // The OSC's AUDIO button when the track is baked into the stream and mpv has
    // nothing to cycle (see `audio-cycle` in scripts/mpv-osc.lua). As above, the
    // module owns the change.
    void audioCycleRequested();
    void tapeLoadedChanged(const QString &url, const QString &name);
    // The TV simulator changed the channel or a new programme began.
    void tvChannelChanged(int number, const QString &name, const QString &programme);
    void shuttleChanged(int direction);
    // Emitted before mpv starts, so others can free the sound card.
    void playbackStarting();
    void pausedChanged(bool paused);

private slots:
    void onProcessFinished();
    void tryConnectIpc();
    void onIpcReadyRead();

private:
    // Hardware video-decode profile, detected once from /proc/device-tree/model.
    enum class VideoProfile { Pi3, Pi4, PiFullKms, Generic };

    void sendCommand(const QJsonArray &args);
    VideoProfile detectVideoProfile() const;
    // Appends the profile-specific --vo/--gpu-context/--hwdec flags (honouring the
    // app-level "mpv_video_args" override) to a forming mpv argument list.
    void appendVideoArgs(QStringList &args) const;
    // App-level "smooth_playback" setting (default ON). On the Pi 3 this selects the
    // smooth zero-copy overlay path; turning it OFF restores the crop-capable scaler path.
    bool smoothPlaybackEnabled() const;
    // App-level "auto_crop" setting (default OFF). When ON, playback starts with
    // panscan=1 so video fills a CRT/4:3 screen by default (still toggleable live).
    bool autoCropEnabled() const;
    // True when the active decode path can't crop (Pi 3 overlay path with smooth
    // playback ON): --panscan blanks the video there. Gates auto-crop and tells
    // the OSC scripts to hide their CROP button.
    bool cropUnavailable() const;
    // App-level "video_output_levels" setting (default "Auto"). Returns the mpv
    // value for --video-output-levels ("limited"/"full"), or empty on Auto/unset.
    QString videoOutputLevels() const;

    // App-level "deinterlace" setting (default "Off"). Returns mpv's deinterlace value
    // ("auto"/"yes"), or empty for "Off".
    QString deinterlaceMode() const;

    // Owner token handed to DisplayHandoff, so the app can tell who has the screen.
    static constexpr const char *kHandoffOwner = "mpv";

    AppCore        *m_appCore      = nullptr;
    DisplayHandoff *m_handoff      = nullptr;
    bool m_playbackActive = false;
    VideoProfile  m_videoProfile  = VideoProfile::Generic;
    QProcess     *m_process        = nullptr;
    QLocalSocket *m_ipc            = nullptr;
    QTimer       *m_connectTimer   = nullptr;
    QTimer       *m_watchdogTimer  = nullptr;
    qint64        m_lastIpcEventMs = 0;
    bool          m_paused         = false;  // mirrors mpv's pause property (watchdog exemption)
    int           m_shuttleDir     = 0;
    double        m_shuttleSpeed   = 0;
    QElapsedTimer m_shuttlePress;
    QElapsedTimer m_shuttleReport;
    void          endShuttle();
    QString       m_appRoot;
    QString       m_dataRoot;
    QString       m_socketPath;
    QString       m_inputConfPath;
    QString       m_logFilePath;
    QString       m_subInfoPath;       // JSON map: external sub URL -> friendly name (for the OSC)
    QString       m_titleInfoPath;     // JSON map: playlist entry -> now-playing title (for the OSC)
    QString       m_lastEndFileReason;  // mpv end-file "reason" for the current session
    // Set when this session passed --start; cleared once mpv has applied it. See
    // onIpcReadyRead's playback-restart handling for why the option can't just stay set.
    bool          m_pendingStartClear = false;
    int           m_position     = 0;
    int           m_duration     = 0;
    int           m_playlistPos  = -1;
    bool          m_headlessMode = false;
    bool          m_tvMode = false;
    bool          m_dvdMenuMode = false;
    int           m_displayIndex = 0;   // see setTargetDisplay()
    QString       m_displayScreenName;
    int           m_previousVt   = -1;
    bool          m_hasMpvOscScript     = false;
    bool          m_hasAmbientOscScript = false;
    bool          m_hasMediaKeysScript  = false;

    struct TapeLaunch {
        QString url;
        int audioTrack = 0;
        int subTrack = 0;
        QStringList subFiles;
        QStringList subLangs;
        bool loop = false;
        int playlistStart = -1;
        float transcodeOffsetSec = 0.0f;
        QString plexToken;
        bool muteAudio = false;
        QString oscMode;
        bool shuffle = false;
        QStringList subTitles;
        float imageDurationSec = 0.0f;
        bool imageContent = false;
        QStringList extraArgs;
        QString jellyfinToken;
        QStringList extraUrls;
        QStringList titles;
    };
    TapeLaunch m_tapeLaunch;
    bool m_tapeLaunchLoaded = false;
    int m_tapeStopPositionMs = 0;

    // Session volume memory. A volume the user sets during playback carries into
    // every later play until the app exits (deliberately not written to config:
    // it's an in-the-moment tweak, and mpv.conf stays the baseline after a
    // restart). Mute is never carried over. Not used when the launch has audio
    // disabled (muteAudio). See onIpcReadyRead for how a change is detected.
    double        m_rememberedVolume = -1.0;  // < 0: nothing remembered yet
    double        m_launchVolume     = -1.0;  // first volume mpv reported this launch
    double        m_volumeMax        = 1000.0; // mpv's volume-max this launch (1000 = option ceiling until known)
    bool          m_trackVolume      = false; // this launch has audio
};
