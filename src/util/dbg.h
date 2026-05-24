// 临时调试埋点。配合 lua/lib/dbg.lua 的 sgs.dbg 一起用,所有埋点写到部署目录
// record/debug-<game-id>.log。配合 scripts/build.ps1 -Tail 实时跟日志。
// 详见 .claude/skills/qsanguosha-debug-log。
//
// 用法:
//   QSG_DBG("reveal", "%s round start, hidden=%s", who, generals);
//   QSG_DBG("reveal", "fallthrough");   // 无格式参数也行
//
// 这是**临时**工具,埋点用完应当 git checkout 还原。

#ifndef QSG_UTIL_DBG_H
#define QSG_UTIL_DBG_H

#include <QString>

namespace QsgDbg {
void log(const char *category, const QString &message);
}

#define QSG_DBG(category, ...) ::QsgDbg::log((category), QString::asprintf(__VA_ARGS__))

#endif
