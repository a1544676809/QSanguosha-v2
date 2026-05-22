// qsanguosha-trainer —— NN 训练器入口(P1 阶段为 stub)
// 见 docs/specs/2026-05-15-trainer-design.md
#include <cstdio>
#include <QCoreApplication>
#include "engine.h"

int main(int argc, char *argv[])
{
	QCoreApplication app(argc, argv);

	// 与 src/main.cpp 的 -manual 分支一致:构造一次引擎用于离线初始化。
	Sanguosha = new Engine(true);

	const int generalCount = Sanguosha->getGeneralCount();
	printf("qsanguosha-trainer stub: engine constructed, general count = %d\n",
	       generalCount);

	return generalCount > 0 ? 0 : 1;
}
