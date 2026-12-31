#include "voiceguide.hpp"
#include "oggopusdecoder.hpp"
#include "streetname.hpp"
#include "streetvoice.hpp"
#include "voiceprompt.hpp"
#include "bbportlog.hpp"
#ifdef BBPORT_HAVE_NATIVE_TLS
#include "tlsnetworkaccessmanager.hpp"
#endif

#include <QDir>
#include <QLocale>
#include <QtEndian>

#include <cstring>
#include <QElapsedTimer>
#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegExp>
#include <QSettings>
#include <QUrl>

#include <bb/data/JsonDataAccess>
#include <bb/multimedia/MediaError>
#include <bb/multimedia/MediaPlayer>

using bb::multimedia::MediaPlayer;
using bb::multimedia::MediaError;

namespace {

QString readLine(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}

// 44-byte PCM WAV header, as OggOpusDecoder writes it.
QByteArray wavHeader(int dataSize, int rate, int channels)
{
    QByteArray h(44, '\0');
    uchar *p = reinterpret_cast<uchar *>(h.data());
    memcpy(p, "RIFF", 4);
    qToLittleEndian<quint32>(36 + dataSize, p + 4);
    memcpy(p + 8, "WAVEfmt ", 8);
    qToLittleEndian<quint32>(16, p + 16);
    qToLittleEndian<quint16>(1, p + 20);
    qToLittleEndian<quint16>(channels, p + 22);
    qToLittleEndian<quint32>(rate, p + 24);
    qToLittleEndian<quint32>(rate * channels * 2, p + 28);
    qToLittleEndian<quint16>(channels * 2, p + 32);
    qToLittleEndian<quint16>(16, p + 34);
    memcpy(p + 36, "data", 4);
    qToLittleEndian<quint32>(dataSize, p + 40);
    return h;
}

} // namespace

VoiceGuide::VoiceGuide(QObject *parent) :
    QObject(parent), m_nam(0), m_player(new MediaPlayer(this)),
    m_enabled(false), m_playing(false), m_clipsAvailable(false), m_streetNames(true),
    m_streetsOpened(false),
    m_rate(0), m_channels(0)
{
#ifdef BBPORT_HAVE_NATIVE_TLS
    m_nam = new TlsNetworkAccessManager(this);
#else
    m_nam = new QNetworkAccessManager(this);
#endif
    QSettings settings;
    m_server = settings.value("voice/serverUrl",
                              readLine("/accounts/1000/shared/misc/berryassistant_server.txt")).toString().trimmed();
    while (m_server.endsWith('/')) m_server.chop(1);
    m_token = settings.value("voice/token",
                             readLine("/accounts/1000/shared/misc/berryassistant_token.txt")).toString().trimmed();
    // Clip language follows the UI language (main.cpp): Hungarian or English.
    m_lang = QLocale::system().name().left(2) == "hu" ? "hu" : "en";
    m_clipDir = QDir::currentPath() + "/app/native/assets/voice/" + m_lang;
    m_clipsAvailable = QFile::exists(clipPath("arrived"));
    m_engine = settings.value("voice/engine", "clips").toString() == "server" ? "server" : "clips";
    if (m_engine == "clips" && !m_clipsAvailable && serverConfigured()) m_engine = "server";
    // Offline voice works out of the box, so guidance speaks by default.
    m_enabled = settings.value("voice/on", true).toBool();
    m_streetNames = settings.value("voice/streets", true).toBool();
    connect(m_player, SIGNAL(playbackCompleted()), this, SLOT(onPlaybackCompleted()));
    m_playLimit.setSingleShot(true);
    connect(&m_playLimit, SIGNAL(timeout()), this, SLOT(onPlaybackCompleted()));
    bbportLog(QString("[voice] engine %1, clip %2 (%3), server %4")
                  .arg(m_engine).arg(m_clipsAvailable ? "ok" : "mancanti").arg(m_clipDir)
                  .arg(serverConfigured() ? "configurato" : "non configurato"));
}

void VoiceGuide::configure(const QString &serverUrl, const QString &token)
{
    QString server = serverUrl.trimmed();
    while (server.endsWith('/')) server.chop(1);
    QString accessToken = token.trimmed();
    if (server == m_server && accessToken == m_token) return;

    m_server = server;
    m_token = accessToken;
    QSettings settings;
    settings.setValue("voice/serverUrl", m_server);
    settings.setValue("voice/token", m_token);
    emit configurationChanged();
}

void VoiceGuide::setEngine(const QString &engine)
{
    QString e = engine == "server" ? "server" : "clips";
    if (e == m_engine) return;
    m_engine = e;
    QSettings().setValue("voice/engine", m_engine);
    emit configurationChanged();
}

void VoiceGuide::setStreetNames(bool on)
{
    if (on == m_streetNames) return;
    m_streetNames = on;
    QSettings().setValue("voice/streets", on);
    emit configurationChanged();
}

// One Ogg/Opus clip as PCM. All clips must have the same format, they are chained.
bool VoiceGuide::decodeClip(const QByteArray &opus, const QString &id, QByteArray *pcm)
{
    QByteArray wav;
    if (!OggOpusDecoder::decodeToWav(opus, &wav) || wav.size() < 44) {
        bbportLog("[voice] clip mancante o illeggibile: " + id);
        return false;
    }
    const uchar *h = reinterpret_cast<const uchar *>(wav.constData());
    const int channels = qFromLittleEndian<quint16>(h + 22);
    const int rate = qFromLittleEndian<quint32>(h + 24);
    if (m_rate == 0) { m_rate = rate; m_channels = channels; }
    if (rate != m_rate || channels != m_channels) {
        bbportLog(QString("[voice] clip %1: formato %2 Hz/%3 ch diverso").arg(id).arg(rate).arg(channels));
        return false;
    }
    *pcm = wav.mid(44);
    return true;
}

QByteArray VoiceGuide::recordedStreet(const std::string &name)
{
    if (!m_streetsOpened) {
        m_streetsOpened = true;
        const std::string dir((QDir::currentPath() + "/app/native/assets/voice/").toUtf8().constData());
        m_streetsHu.open(dir + "streets-hu.pack");
        m_streetsEn.open(dir + "streets-en.pack");
        bbportLog(QString("[voice] recorded street names: %1").arg(m_streetsHu.count()));
    }
    // An English guide says road numbers in English; names exist in Hungarian only.
    std::string clip = m_lang == "hu" ? std::string() : m_streetsEn.clip(name);
    if (clip.empty()) clip = m_streetsHu.clip(name);
    QByteArray pcm;
    if (!clip.empty()) decodeClip(QByteArray(clip.data(), int(clip.size())), "street", &pcm);
    return pcm;
}

// The name as PCM in the clips' format, empty when it cannot be read.
QByteArray VoiceGuide::streetPcm(const QString &name)
{
    if (m_streets.contains(name)) return m_streets.value(name);
    const std::string utf8(name.toUtf8().constData());
    const std::string lang = StreetName::isHungarian(utf8) ? "hu" : m_lang.toLatin1().constData();
    const QString data = QDir::currentPath() + "/app/native/assets";
    QElapsedTimer t;
    t.start();
    std::vector<short> samples;
    QByteArray pcm = recordedStreet(utf8);
    if (!pcm.isEmpty()) {
        bbportLog(QString("[voice] street name recorded, %1 ms").arg(t.elapsed()));
    } else if (StreetVoice::synthesize(data.toUtf8().constData(), lang, StreetName::spoken(utf8, lang), m_rate, &samples)) {
        pcm.reserve(int(samples.size()) * m_channels * 2);
        for (size_t i = 0; i < samples.size(); ++i)
            for (int c = 0; c < m_channels; ++c)
                pcm.append(reinterpret_cast<const char *>(&samples[i]), 2);
        bbportLog(QString("[voice] street name read in %1 ms").arg(t.elapsed()));
    } else {
        bbportLog("[voice] street name could not be read");
    }
    if (m_streets.size() >= 20) m_streets.clear();
    m_streets.insert(name, pcm);
    return pcm;
}

QString VoiceGuide::clipPath(const QString &id) const
{
    return m_clipDir + "/" + id + ".opus";
}

void VoiceGuide::prompt(const QStringList &clips, const QString &text)
{
    if (!m_enabled) return;
    if (m_engine == "clips") {
        if (!clips.isEmpty()) playClips(clips);
    } else {
        say(text);
    }
}

void VoiceGuide::test()
{
    if (m_engine == "clips") {
        // Hungarian in both languages: that is what is heard on the road.
        playClips(QStringList() << "dist_300" << "turn_right"
                                << VoicePrompt::streetPrefix() + QString("Rákóczi út")
                                << "then" << "keep_left");
    } else if (serverConfigured()) {
        bool was = m_enabled;
        m_enabled = true;
        say(tr("In 300 meters, turn right."));
        m_enabled = was;
    }
}

void VoiceGuide::playClips(const QStringList &clips)
{
    if (!m_clipsAvailable) return;
    if (m_reply) m_reply->abort();
    QElapsedTimer t;
    t.start();
    QByteArray pcm;
    for (int i = 0; i < clips.size(); ++i) {
        const QString &id = clips.at(i);
        if (id.startsWith(VoicePrompt::streetPrefix())) {
            // After its turn's clip, so the format is known.
            if (m_streetNames && m_rate > 0) pcm += streetPcm(id.mid(int(strlen(VoicePrompt::streetPrefix()))));
            continue;
        }
        if (!m_pcm.contains(id)) {
            QFile f(clipPath(id));
            QByteArray one;
            if (!f.open(QIODevice::ReadOnly)) {
                bbportLog("[voice] clip mancante o illeggibile: " + id);
                continue;
            }
            if (!decodeClip(f.readAll(), id, &one)) continue;
            m_pcm.insert(id, one);
        }
        pcm += m_pcm.value(id);
    }
    if (pcm.isEmpty()) return;
    bbportLog(QString("[voice] \"%1\" in %2 ms").arg(clips.join(" ")).arg(t.elapsed()));
    playWav(wavHeader(pcm.size(), m_rate, m_channels) + pcm);
}

void VoiceGuide::setEnabled(bool on)
{
    if (on == m_enabled) return;
    m_enabled = on;
    QSettings().setValue("voice/on", on);
    if (!on) {
        if (m_reply) m_reply->abort();
        m_pendingPath.clear();
        m_playLimit.stop();
        m_player->stop();
        m_playing = false;
    }
    emit enabledChanged();
}

// Street abbreviations as Google writes them, which Piper would spell out.
QString VoiceGuide::normalize(const QString &text)
{
    QString t = text;
    t.replace(QString::fromUtf8("·"), ",");
    t.replace(QRegExp("\\bP\\.zz?a\\b"), "Piazza");
    t.replace(QRegExp("\\bP\\.le\\b"), "Piazzale");
    t.replace(QRegExp("\\bV\\.le\\b"), "Viale");
    t.replace(QRegExp("\\bC\\.so\\b"), "Corso");
    t.replace(QRegExp("\\bL\\.go\\b"), "Largo");
    t.replace(QRegExp("\\bV\\.lo\\b"), "Vicolo");
    t.replace(QRegExp("\\bS\\.S\\.\\s*"), "Strada Statale ");
    t.replace(QRegExp("\\bS\\.P\\.\\s*"), "Strada Provinciale ");
    t.replace(QRegExp("\\bSS(\\d+)"), "Strada Statale \\1");
    t.replace(QRegExp("\\bSP(\\d+)"), "Strada Provinciale \\1");
    t.replace(QRegExp("\\bA(\\d+)\\b"), "A \\1");
    return t.simplified();
}

void VoiceGuide::say(const QString &text)
{
    if (!m_enabled || !serverConfigured() || text.trimmed().isEmpty()) return;
    const QString spoken = normalize(text);
    if (m_reply) m_reply->abort();   // an older prompt still downloading is stale now

    QVariantMap body;
    body["text"] = spoken;
    QByteArray json;
    bb::data::JsonDataAccess jda;
    jda.saveToBuffer(body, &json);
    QNetworkRequest req(QUrl(m_server + "/v1/tts"));
    req.setRawHeader("Content-Type", "application/json");
    req.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    m_reply = m_nam->post(req, json);
    m_reply->setProperty("text", spoken);
    connect(m_reply, SIGNAL(finished()), this, SLOT(onReply()));
}

void VoiceGuide::onReply()
{
    QNetworkReply *r = qobject_cast<QNetworkReply *>(sender());
    if (!r) return;
    r->deleteLater();
    if (r != m_reply || r->error() == QNetworkReply::OperationCanceledError || !m_enabled) return;
    int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    QByteArray audio = r->readAll();
    if (status != 200 || audio.isEmpty()) {
        bbportLog(QString("[voice] sintesi fallita (HTTP %1)").arg(status));
        return;
    }
    QByteArray wav;
    if (audio.startsWith("OggS")) {
        QElapsedTimer t;
        t.start();
        if (!OggOpusDecoder::decodeToWav(audio, &wav)) {
            bbportLog("[voice] decodifica Opus fallita");
            return;
        }
        bbportLog(QString("[voice] \"%1\": %2 byte Opus -> WAV in %3 ms")
                      .arg(r->property("text").toString()).arg(audio.size()).arg(t.elapsed()));
    } else {
        wav = audio;   // the server's WAV fallback
    }
    playWav(wav);
}

void VoiceGuide::playWav(const QByteArray &wav)
{
    // Two files: never write the one that is playing (a third prompt used to).
    QString path = QDir::homePath() + "/openberrymaps_voice0.wav";
    if (path == m_playingPath) path = QDir::homePath() + "/openberrymaps_voice1.wav";
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(wav) != wav.size()) return;
    f.close();
    if (m_playing) m_pendingPath = path;   // after the current prompt
    else play(path);
}

void VoiceGuide::play(const QString &path)
{
    m_player->stop();
    m_player->setSourceUrl(QUrl::fromLocalFile(path));
    MediaError::Type err = m_player->play();
    m_playing = err == MediaError::None;
    m_playingPath = path;
    if (m_playing) {
        QFile f(path);
        qint64 ms = 10000;
        if (f.open(QIODevice::ReadOnly)) {
            const QByteArray h = f.read(44);
            const quint32 perSecond = h.size() == 44
                ? qFromLittleEndian<quint32>(reinterpret_cast<const uchar *>(h.constData()) + 28) : 0;
            if (perSecond > 0) ms = f.size() * 1000 / perSecond;
        }
        m_playLimit.start(int(qBound(Q_INT64_C(0), ms, Q_INT64_C(60000))) + 3000);
    }
    if (!m_playing) bbportLog(QString("[voice] riproduzione fallita: %1").arg(int(err)));
}

void VoiceGuide::onPlaybackCompleted()
{
    m_playLimit.stop();
    m_playing = false;
    if (!m_pendingPath.isEmpty()) {
        QString next = m_pendingPath;
        m_pendingPath.clear();
        play(next);
    }
}
