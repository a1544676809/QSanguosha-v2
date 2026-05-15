#ifndef _SELFTEST_H
#define _SELFTEST_H

// 无头自对战冒烟测试:不开 GUI,跑若干局全 AI 标准身份局到结束。
// 返回进程退出码:0 = 全部正常结束;非 0 = 崩溃 / 超时 / 初始化失败。
int runSelfTest(int gameCount);

#endif
