#ifdef ANDROID

#include "android_assets.h"
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QDebug>
#include <QDirIterator>

// Helper function to find the actual game data directory
static QString findGameDataDirectory()
{
    QString appDir = QCoreApplication::applicationDirPath() + "/..";
    QDir dir(appDir);

    // Look for directory containing essential game files
    QStringList possibleDirs = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);

    foreach (const QString &dirName, possibleDirs) {
        QString testPath = appDir + "/" + dirName;
        QDir testDir(testPath);

        // Check for essential game directories/files
        if (testDir.exists("image") && testDir.exists("lua") && testDir.exists("config.ini")) {
            qDebug() << "Found game data directory:" << dirName;
            return testPath;
        }
    }

    // Fallback to current directory
    qDebug() << "Game data directory not found, using current directory";
    return QCoreApplication::applicationDirPath();
}

QString AndroidAssets::getWritableDataPath()
{
    // Use external storage so users can access and modify files
    QString externalPath = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    QString gamePath = externalPath + "/QSanguosha";

    // Fallback to app-specific external storage if generic fails
    if (externalPath.isEmpty()) {
        externalPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        gamePath = externalPath;
    }

    qDebug() << "Game data path:" << gamePath;
    return gamePath;
}

bool AndroidAssets::ensureDirectoryExists(const QString &path)
{
    QDir dir;
    if (!dir.exists(path)) {
        return dir.mkpath(path);
    }
    return true;
}

bool AndroidAssets::copyAssetFile(const QString &assetPath, const QString &targetPath)
{
    // Ensure target directory exists
    QFileInfo targetInfo(targetPath);
    if (!ensureDirectoryExists(targetInfo.absolutePath())) {
        qWarning() << "Failed to create directory:" << targetInfo.absolutePath();
        return false;
    }
    
    // Check if target file already exists and is newer
    if (QFile::exists(targetPath)) {
        // For now, skip existing files to avoid overwriting user data
        return true;
    }
    
    // Copy from assets (Qt resource system)
    QString resourcePath = ":/assets/" + assetPath;
    QFile sourceFile(resourcePath);
    
    if (!sourceFile.exists()) {
        qWarning() << "Asset file not found:" << resourcePath;
        return false;
    }
    
    if (!sourceFile.copy(targetPath)) {
        qWarning() << "Failed to copy asset:" << assetPath << "to" << targetPath;
        return false;
    }
    
    // Make the copied file writable
    QFile::setPermissions(targetPath, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
    
    qDebug() << "Copied asset:" << assetPath << "to" << targetPath;
    return true;
}

bool AndroidAssets::copyAssetDir(const QString &assetDir, const QString &targetDir)
{
    if (!ensureDirectoryExists(targetDir)) {
        qWarning() << "Failed to create target directory:" << targetDir;
        return false;
    }
    
    QString resourceDir = ":/assets/" + assetDir;
    QDirIterator it(resourceDir, QDirIterator::Subdirectories);
    
    bool success = true;
    while (it.hasNext()) {
        QString assetFile = it.next();
        QFileInfo info(assetFile);
        
        if (info.isFile()) {
            QString relativePath = assetFile.mid(resourceDir.length() + 1);
            QString targetFile = targetDir + "/" + relativePath;
            
            if (!copyAssetFile(assetDir + "/" + relativePath, targetFile)) {
                success = false;
            }
        }
    }
    
    return success;
}

bool AndroidAssets::copyAssetsToWritableLocation()
{
    QString dataPath = getWritableDataPath();
    qDebug() << "Copying assets to:" << dataPath;
    
    bool success = true;
    
    // Copy essential directories
    QStringList assetDirs = {
        "lua",
        "font",
        "qss",
        "image/system",  // Copy only essential system images
        "lang"
    };
    
    for (const QString &dir : assetDirs) {
        QString targetDir = dataPath + "/" + dir;
        if (!copyAssetDir(dir, targetDir)) {
            qWarning() << "Failed to copy asset directory:" << dir;
            success = false;
        }
    }

    // Special handling for background images - copy directly from game data folder
    QString gameDataPath = findGameDataDirectory();
    QString backdropSourceDir = gameDataPath + "/image/system/backdrop";
    QString backdropTargetDir = dataPath + "/image/system/backdrop";

    qDebug() << "Copying background images from:" << backdropSourceDir;
    qDebug() << "To:" << backdropTargetDir;

    if (!ensureDirectoryExists(backdropTargetDir)) {
        qWarning() << "Failed to create backdrop directory:" << backdropTargetDir;
        success = false;
    } else {
        QDir sourceDir(backdropSourceDir);
        if (sourceDir.exists()) {
            QStringList nameFilters;
            nameFilters << "*.jpg" << "*.jpeg" << "*.png" << "*.bmp";
            QStringList backgroundFiles = sourceDir.entryList(nameFilters, QDir::Files);

            qDebug() << "Found" << backgroundFiles.size() << "background files to copy";

            for (const QString &file : backgroundFiles) {
                QString sourcePath = sourceDir.absoluteFilePath(file);
                QString targetPath = backdropTargetDir + "/" + file;

                // Skip if target already exists to avoid overwriting user files
                if (!QFile::exists(targetPath)) {
                    if (QFile::copy(sourcePath, targetPath)) {
                        QFile::setPermissions(targetPath, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
                        qDebug() << "Copied background:" << file;
                    } else {
                        qWarning() << "Failed to copy background:" << file;
                        success = false;
                    }
                } else {
                    qDebug() << "Background already exists, skipping:" << file;
                }
            }
        } else {
            qWarning() << "Source backdrop directory not found:" << backdropSourceDir;
            success = false;
        }
    }
    
    // Copy essential files
    QStringList assetFiles = {
        "config.ini",
        "sanguosha.qm",
        "qt_zh_CN.qm"
    };
    
    for (const QString &file : assetFiles) {
        QString targetFile = dataPath + "/" + file;
        if (!copyAssetFile(file, targetFile)) {
            qWarning() << "Failed to copy asset file:" << file;
            success = false;
        }
    }

    // Special handling for config.ini - create default if not exists
    QString configPath = dataPath + "/config.ini";
    if (!QFile::exists(configPath)) {
        qDebug() << "Creating default config.ini for Android at:" << configPath;
        createDefaultConfig(configPath);
    } else {
        qDebug() << "config.ini already exists at:" << configPath;
    }
    
    return success;
}

bool AndroidAssets::createDefaultConfig(const QString &configPath)
{
    QFile configFile(configPath);
    if (!configFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        qWarning() << "Failed to create config file:" << configPath;
        return false;
    }

    QTextStream out(&configFile);

    // Write default Android configuration
    out << "[General]\n";
    out << "GameMode=02p\n";
    out << "UserName=Player\n";
    out << "ServerName=Player's server\n";
    out << "Address=\n";
    out << "HostAddress=127.0.0.1\n";
    out << "ServerPort=9527\n";
    out << "EnableAI=true\n";
    out << "AIDelay=1000\n";
    out << "EnableBgMusic=false\n";  // Disabled for Android
    out << "EnableEffects=true\n";
    out << "BGMVolume=1.0\n";
    out << "EffectVolume=1.0\n";
    out << "BackgroundImage=image/system/backdrop/new-version.jpg\n";
    out << "UseFullSkin=true\n";
    out << "EnableHotKey=false\n";  // Disabled for Android
    out << "NeverNullifyMyTrick=false\n";
    out << "EnableLastWord=true\n";
    out << "BubbleChatboxKeepTime=2000\n";
    out << "CountDownSeconds=3\n";
    out << "OperationTimeout=15\n";
    out << "OperationNoLimit=false\n";
    out << "EnableAutoTarget=true\n";
    out << "EnableIntellectualSelection=true\n";
    out << "EnableDoubleClick=true\n";
    out << "EnableAutoPreshow=false\n";
    out << "EnableAutoSaveRecord=false\n";
    out << "RecordSavePath=records\n";
    out << "NetworkInterface=\n";
    out << "ChatFont=@Arial,9,-1,5,50,0,0,0,0,0\n";
    out << "UIFont=@Arial,9,-1,5,50,0,0,0,0,0\n";
    out << "TextEditFont=@Arial,9,-1,5,50,0,0,0,0,0\n";

    configFile.close();
    qDebug() << "Created default config.ini at:" << configPath;
    return true;
}

bool AndroidAssets::checkQmlFilesExist()
{
    QString dataPath = getWritableDataPath();
    QString uiScriptDir = dataPath + "/ui-script";

    // 确保ui-script目录存在
    if (!ensureDirectoryExists(uiScriptDir)) {
        qWarning() << "Failed to create ui-script directory:" << uiScriptDir;
        return false;
    }

    qDebug() << "QML files should be manually placed in:" << uiScriptDir;
    qDebug() << "Android QML directory is equivalent to PC's [game_folder]/ui-script";

    // 检查关键QML文件是否存在
    QStringList essentialQmlFiles = {
        "animation.qml",
        "Default.qml"
    };

    bool allExist = true;
    for (const QString &qmlFile : essentialQmlFiles) {
        QString targetPath = uiScriptDir + "/" + qmlFile;
        if (QFile::exists(targetPath)) {
            qDebug() << "QML file exists:" << qmlFile;
        } else {
            qWarning() << "QML file missing:" << qmlFile << "at" << targetPath;
            allExist = false;
        }
    }

    if (!allExist) {
        qWarning() << "Some essential QML files are missing.";
        qWarning() << "Please manually copy QML files to:" << uiScriptDir;
    }

    return allExist;
}

#endif // ANDROID
