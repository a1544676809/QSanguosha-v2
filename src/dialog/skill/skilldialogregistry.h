#ifndef _SKILL_DIALOG_REGISTRY_H
#define _SKILL_DIALOG_REGISTRY_H

class Skill;
class QDialog;

// UI 层。据 skill->dialogInfo() 的描述符造(或取缓存的)对话框。
// 描述符 type 为空 -> 返回 nullptr。是引擎技能与 QtWidgets 对话框之间唯一的桥。
class SkillDialogRegistry
{
public:
    static QDialog *dialogFor(const Skill *skill);
};

#endif
