#ifndef VOICEGUIDE_HPP_
#define VOICEGUIDE_HPP_

#include <QObject>
#include <QString>
#include <QByteArray>
#include <QPointer>
#include <QHash>
#include <QStringList>
#include <QTimer>

#include "streetclips.hpp"

class QNetworkAccessManager;
class QNetworkReply;
namespace bb { namespace multimedia { class MediaPlayer; } }

// Spoken navigation prompts (PROGETTO.md §23, issue #41).
//
// BB10 has no text-to-speech API. Two engines:
// - "clips" (default, offline, no account): short Ogg/Opus phrases recorded
//   with Piper at build time (tools/voice/), shipped in assets/voice/<lang>/
//   and chained into one WAV per prompt (see VoicePrompt). The frequent
//   Hungarian street names are recorded too (StreetClips); eSpeak NG reads the
//   others (StreetVoice), less clearly.
// - "server": free text goes to the BerryAssistant
// server (Piper, Italian voice "paola") via POST /v1/tts, which answers with
// ~10 KB of Ogg/Opus; libopus decodes it to WAV and the system MediaPlayer
// plays it. Server URL and token are BerryAssistant's own files on the phone:
//   /accounts/1000/shared/misc/berryassistant_server.txt
//   /accounts/1000/shared/misc/berryassistant_token.txt
// A newer prompt replaces one still downloading; one that arrives while
// another is playing waits for it (latest wins).
class VoiceGuide : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool available READ available NOTIFY configurationChanged)
    Q_PROPERTY(QString engine READ engine WRITE setEngine NOTIFY configurationChanged)
    Q_PROPERTY(bool clipsAvailable READ clipsAvailable CONSTANT)
    // Say the street to turn into (offline voice; the server always does).
    Q_PROPERTY(bool streetNames READ streetNames WRITE setStreetNames NOTIFY configurationChanged)
    Q_PROPERTY(QString serverUrl READ serverUrl NOTIFY configurationChanged)
    Q_PROPERTY(QString token READ token NOTIFY configurationChanged)
public:
    explicit VoiceGuide(QObject *parent = 0);

    bool enabled() const { return m_enabled; }
    void setEnabled(bool on);
    bool available() const { return m_engine == "clips" ? m_clipsAvailable : serverConfigured(); }
    bool serverConfigured() const { return !m_server.isEmpty() && !m_token.isEmpty(); }
    QString engine() const { return m_engine; }
    void setEngine(const QString &engine);
    bool clipsAvailable() const { return m_clipsAvailable; }
    bool streetNames() const { return m_streetNames; }
    void setStreetNames(bool on);
    QString serverUrl() const { return m_server; }
    QString token() const { return m_token; }

    Q_INVOKABLE void say(const QString &text);
    // A navigation prompt: the clip chain for the offline engine and the
    // same prompt as text for the server engine. Empty clips = say nothing
    // offline.
    void prompt(const QStringList &clips, const QString &text);
    Q_INVOKABLE void test();
    Q_INVOKABLE void configure(const QString &serverUrl, const QString &token);

signals:
    void enabledChanged();
    void configurationChanged();

private slots:
    void onReply();
    void onPlaybackCompleted();

private:
    static QString normalize(const QString &text);
    void play(const QString &path);
    void playWav(const QByteArray &wav);
    void playClips(const QStringList &clips);
    QString clipPath(const QString &id) const;
    bool decodeClip(const QByteArray &opus, const QString &id, QByteArray *pcm);
    QByteArray streetPcm(const QString &name);
    QByteArray recordedStreet(const std::string &name);

    QNetworkAccessManager *m_nam;
    bb::multimedia::MediaPlayer *m_player;
    QPointer<QNetworkReply> m_reply;
    QString m_server, m_token;
    QString m_engine;          // "clips" | "server"
    QString m_clipDir;         // assets/voice/<lang>
    QString m_lang;            // clip language, "hu" | "en"
    bool m_clipsAvailable;
    bool m_streetNames;
    QHash<QString, QByteArray> m_pcm;   // decoded clip PCM (16-bit), by id
    QHash<QString, QByteArray> m_streets;   // names already said, by name
    StreetClips m_streetsHu, m_streetsEn;   // opened with the first name
    bool m_streetsOpened;
    int m_rate, m_channels;
    bool m_enabled;
    bool m_playing;
    // playbackCompleted() does not always come (a call, another app taking the sound):
    // without this limit the voice then stayed silent for the rest of the trip.
    QTimer m_playLimit;
    QString m_playingPath;
    QString m_pendingPath;
};

#endif /* VOICEGUIDE_HPP_ */
