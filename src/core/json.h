/********************************************************************
    Copyright (c) 2013-2015 - Mogara

    This file is part of QSanguosha-Hegemony.

    This game is free software; you can redistribute it and/or
    modify it under the terms of the GNU General Public License as
    published by the Free Software Foundation; either version 3.0
    of the License, or (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
    General Public License for more details.

    See the LICENSE file for more details.

    Mogara
    *********************************************************************/

#ifndef JSON_H
#define JSON_H

//Directly apply two containers of Qt here. Reimplement the 2 classes if necessary.
typedef QVariantList JsonArray;
typedef QVariantMap JsonObject;

class JsonDocument
{
public:
    JsonDocument();
    JsonDocument(const QVariant &var);

    JsonDocument(const JsonArray &array);
    JsonDocument(const JsonObject &object);

    QByteArray toJson(bool isIndented = false) const;
    static JsonDocument fromJson(const QByteArray &json, bool allowComment = false);
    static JsonDocument fromFilePath(const QString &path, bool allowComment = true);

    inline bool isArray() const
    {
        return value.userType() == QMetaType::QVariantList;
    }
    inline bool isObject() const
    {
        return value.userType() == QMetaType::QVariantMap;
    }
    inline bool isValid() const
    {
        return valid;
    }

    inline JsonArray array() const
    {
        return value.value<JsonArray>();
    }
    inline JsonObject object() const
    {
        return value.value<JsonObject>();
    }
    inline const QVariant& toVariant() const
    {
        return value;
    }
    inline const QString errorString() const
    {
        return error;
    }

protected:
    QVariant value;
    bool valid = true;
    QString error;
};

namespace JsonUtils {

    inline bool isNumber(const QVariant &var)
    {
        //JSON 数字类型。Qt6 起 QJsonValue 区分整数,整型经 toVariant() 会变成
        //LongLong/ULongLong(Qt5 一律是 Double),不补上这两种会把整数误判成非数字
        return var.userType() == QMetaType::Double || var.userType() == QMetaType::Int
            || var.userType() == QMetaType::UInt || var.userType() == QMetaType::LongLong
            || var.userType() == QMetaType::ULongLong;
    }

    inline bool isString(const QVariant &var)
    {
        return var.userType() == QMetaType::QString;
    }

    inline bool isBool(const QVariant &var)
    {
        return var.userType() == QMetaType::Bool;
    }

    // 严格判数组。Qt6 起 QVariant(QString).canConvert<QVariantList>() 返回 true
    // (字符串被视作 QChar 序列),会把 "abc.ogg" 这种本意是文件名的串误判成数组,
    // value<JsonArray>() 切成单字符列表 → 后续按文件名查找全失败。要"这真的是个
    // JSON 数组吗",用这个,不要用 canConvert<JsonArray>。
    inline bool isArray(const QVariant &var)
    {
        return var.userType() == QMetaType::QVariantList;
    }

    bool isStringArray(const QVariant &var, unsigned from, unsigned to);
    bool isNumberArray(const QVariant &var, unsigned from, unsigned to);

    QVariant toJsonArray(const QList<int> &intArray);
    QVariant toJsonArray(const QStringList &stringArray);

    bool tryParse(const QVariant &, int &);
    bool tryParse(const QVariant &, double &);
    bool tryParse(const QVariant &, bool &);

    bool tryParse(const QVariant &var, QStringList &list);
    bool tryParse(const QVariant &var, QList<int> &list);
    bool tryParse(const QVariant &arg, QRect &result);
    bool tryParse(const QVariant &arg, QSize &result);
    bool tryParse(const QVariant &arg, QPoint &result);
    bool tryParse(const QVariant &arg, QColor &result);
    bool tryParse(const QVariant &arg, Qt::Alignment &align);
}

#endif // JSON_H