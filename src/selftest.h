#ifndef _SELFTEST_H
#define _SELFTEST_H

// 无头自对战冒烟测试:不开 GUI,跑若干局全 AI 身份局到结束。
// mode:对局模式串(如 "08p" 8 人身份局、"05p" 5 人身份局)。
// 返回进程退出码:0 = 全部正常结束;非 0 = 崩溃 / 超时 / 初始化失败。
int runSelfTest(int gameCount, const QString &mode);

// 遍历所有带非空 dialogInfo() 的技能,逐个走 SkillDialogRegistry::dialogFor(),
// 断言返回非空。覆盖 getDialog 解耦后的全部技能对话框描述符。
// 需 QApplication(QDialog 是 QWidget),故独立于跑在 QCoreApplication 下的 -selftest。
// 返回进程退出码:0 = 全过;非 0 = 有技能造对话框失败。
int runDialogCheck();

#endif
