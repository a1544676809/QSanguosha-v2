#include "audio.h"
#include "settings.h"
#include "vfs.h"

// 全平台统一音频方案改用 miniaudio(单头文件,public domain/MIT,开源)。
// Windows 走 WASAPI/WinMM,Android 走 AAudio/OpenSL ES,内置 ogg/flac/wav 解码,
// 不再依赖专有的 FMOD。
#if defined(_WIN32)
// windows.h(Qt 头在 Windows 上间接引入)会预定义 PLAYBACK_LEFT/RIGHT/MONO,
// 与 stb_vorbis 实现内部同名宏冲突,先清除。
#undef PLAYBACK_LEFT
#undef PLAYBACK_RIGHT
#undef PLAYBACK_MONO
#endif
// miniaudio 的 vorbis 后端只用 float API,无需 stb 整数转换(其 PLAYBACK_*
// 宏在部分平台/编译器下会与已有宏冲突,直接跳过该段)。
#define STB_VORBIS_NO_INTEGER_CONVERSION
#define STB_VORBIS_IMPLEMENTATION
#include "stb_vorbis.c"
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#ifdef ANDROID
#include "android_assets.h"
#endif

#include <QDebug>
#include <QHash>
#include <QList>
#include <QTimer>
#include <QObject>

namespace {

ma_engine *g_engine = nullptr;
// 正在播放的一次性音效:文件名 -> 实例列表(同一文件可并发)。
QHash<QString, QList<ma_sound *>> g_effects;
ma_sound *g_bgm = nullptr;
QString g_bgmPlaying;
QTimer *g_updateTimer = nullptr;

// Android 上音频资源已由 AndroidAssets 复制到可写数据目录(也是工作目录),
// miniaudio 是原生库、不走 Qt 虚拟文件系统,必须拼绝对路径给它。
// 统一资源层(VFS):addon 可覆盖任意音频;Android 内置音频仍锚定可写目录。
QString resolveAudioPath(const QString &filename)
{
#ifdef ANDROID
    const QString resolved = VFS::instance()->resolve(filename);
    if (!resolved.isEmpty())
        return resolved;
    return AndroidAssets::getWritableDataPath() + "/" + filename;
#else
    return VFS::resolveOrSelf(filename);
#endif
}

// 用 miniaudio 从文件初始化一个声音。Windows 上必须走宽字符 API:
// ma_sound_init_from_file() 内部用 fopen() 打开,中文/UTF-8 路径在 Windows
// 的 fopen 下打不开(取决于进程代码页),导致 BGM/音效静默失败。宽字符版
// ma_sound_init_from_file_w() 用 _wfopen 正确处理任意 Unicode 路径。
ma_result initSoundFromFile(ma_engine *engine, const QString &path, ma_uint32 flags, ma_sound *out)
{
#if defined(_WIN32)
    return ma_sound_init_from_file_w(engine, path.toStdWString().c_str(), flags, nullptr, nullptr, out);
#else
    return ma_sound_init_from_file(engine, path.toUtf8().constData(), flags, nullptr, nullptr, out);
#endif
}

// 回收已停止、且非循环的一次性音效,避免泄漏与重复统计。
void recycleFinishedEffects()
{
    if (!g_engine)
        return;
    for (auto it = g_effects.begin(); it != g_effects.end();) {
        QList<ma_sound *> &list = it.value();
        for (int i = 0; i < list.size();) {
            ma_sound *s = list[i];
            if (!ma_sound_is_playing(s)) {
                ma_sound_uninit(s);
                delete s;
                list.removeAt(i);
            } else {
                ++i;
            }
        }
        if (list.isEmpty())
            it = g_effects.erase(it);
        else
            ++it;
    }
}

} // namespace

void Audio::init()
{
    if (g_engine)
        return;

    ma_engine_config cfg = ma_engine_config_init();
    // Android 上不限后端,让 miniaudio 自动在 AAudio / OpenSL ES 里挑可用的。
    g_engine = new ma_engine;
    ma_result res = ma_engine_init(&cfg, g_engine);
    if (res != MA_SUCCESS) {
        qDebug("Audio::init: ma_engine_init failed: %s (0x%x)",
               ma_result_description(res), (unsigned)res);
        delete g_engine;
        g_engine = nullptr;
        return;
    }

    // 轻量定时器回收已停止的一次性音效(混音由设备回调驱动,无需手动 update)。
    if (!g_updateTimer) {
        g_updateTimer = new QTimer;
        QObject::connect(g_updateTimer, &QTimer::timeout, [] {
            if (g_engine)
                recycleFinishedEffects();
        });
        g_updateTimer->start(50);
    }
}

void Audio::quit()
{
    if (g_updateTimer) {
        g_updateTimer->stop();
        delete g_updateTimer;
        g_updateTimer = nullptr;
    }
    stop();
    if (g_engine) {
        ma_engine_uninit(g_engine);
        delete g_engine;
        g_engine = nullptr;
    }
}

void Audio::play(const QString &filename, bool superpose)
{
    if (!g_engine)
        return;

    recycleFinishedEffects();

    if (!superpose) {
        auto it = g_effects.constFind(filename);
        if (it != g_effects.constEnd())
            for (const ma_sound *s : *it)
                if (ma_sound_is_playing(s))
                    return; // 不叠加:同一音效已在播则忽略
    }

    ma_sound *s = new ma_sound;
    ma_result r = initSoundFromFile(
        g_engine, resolveAudioPath(filename),
        MA_SOUND_FLAG_ASYNC | MA_SOUND_FLAG_NO_SPATIALIZATION | MA_SOUND_FLAG_NO_PITCH, s);
    if (r != MA_SUCCESS) {
        qDebug("Audio: init sound %s failed: %s", qPrintable(resolveAudioPath(filename)),
               ma_result_description(r));
        delete s;
        return;
    }
    ma_sound_set_volume(s, Config.EffectVolume);
    ma_sound_start(s);
    g_effects[filename].append(s);
}

void Audio::stop()
{
    if (!g_engine)
        return;
    if (g_bgm) {
        ma_sound_stop(g_bgm);
        ma_sound_uninit(g_bgm);
        delete g_bgm;
        g_bgm = nullptr;
        g_bgmPlaying.clear();
    }
    for (auto it = g_effects.begin(); it != g_effects.end(); ++it)
        for (ma_sound *s : it.value()) {
            ma_sound_stop(s);
            ma_sound_uninit(s);
            delete s;
        }
    g_effects.clear();
}

void Audio::playBGM(const QString &filename)
{
    if (!g_engine || g_bgmPlaying == resolveAudioPath(filename))
        return;
    if (g_bgm) {
        ma_sound_stop(g_bgm);
        ma_sound_uninit(g_bgm);
        delete g_bgm;
        g_bgm = nullptr;
    }
    ma_sound *s = new ma_sound;
    ma_result r = initSoundFromFile(
        g_engine, resolveAudioPath(filename),
        MA_SOUND_FLAG_ASYNC | MA_SOUND_FLAG_NO_SPATIALIZATION | MA_SOUND_FLAG_NO_PITCH, s);
    if (r != MA_SUCCESS) {
        qDebug("Audio: init BGM %s failed: %s", qPrintable(resolveAudioPath(filename)),
               ma_result_description(r));
        delete s;
        return;
    }
    ma_sound_set_looping(s, true);
    ma_sound_set_volume(s, Config.FrontBGMVolume);
    ma_sound_start(s);
    g_bgm = s;
    g_bgmPlaying = resolveAudioPath(filename);
}

void Audio::setBGMVolume(float volume)
{
    if (g_bgm)
        ma_sound_set_volume(g_bgm, volume);
}

void Audio::stopBGM()
{
    if (g_bgm) {
        ma_sound_stop(g_bgm);
        ma_sound_uninit(g_bgm);
        delete g_bgm;
        g_bgm = nullptr;
    }
    g_bgmPlaying.clear();
}

QString Audio::getVersion()
{
    return QStringLiteral("miniaudio %1").arg(ma_version_string());
}
