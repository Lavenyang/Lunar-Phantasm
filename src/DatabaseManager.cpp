#include "DatabaseManager.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlQueryModel>
#include <QUuid>
#include <utility>

// 先释放最后一份连接句柄，再从 Qt 的连接表中移除它。
DatabaseManager::~DatabaseManager()
{
    const QString name = db.connectionName();
    db = QSqlDatabase();
    if (!name.isEmpty())
        QSqlDatabase::removeDatabase(name);
}

// 首次启动自动创建目录和表。命名连接允许测试库与正式库互不干扰。
bool DatabaseManager::open(const QString &path)
{
    if (db.isOpen()) {
        message = QStringLiteral("战绩连接已打开");
        return false;
    }
    // :memory: 是 SQLite 的内存库标识，不能作为 Qt 资源路径处理。
    if (path.isEmpty() || (path != ":memory:" && !QDir().mkpath(QFileInfo(path).absolutePath()))) {
        message = QStringLiteral("战绩目录不可用");
        return false;
    }
    if (!QSqlDatabase::isDriverAvailable("QSQLITE")) {
        message = QStringLiteral("未找到 QSQLITE 插件");
        return false;
    }
    if (!db.isValid())
        db = QSqlDatabase::addDatabase("QSQLITE", QUuid::createUuid().toString());
    db.setDatabaseName(path);
    db.setConnectOptions("QSQLITE_BUSY_TIMEOUT=500");
    if (!db.open()) {
        message = db.lastError().text();
        return false;
    }
    QSqlQuery query(db);
    if (!query.exec(R"(CREATE TABLE IF NOT EXISTS game_records (
        id INTEGER PRIMARY KEY AUTOINCREMENT,
        played_at TEXT NOT NULL,
        score INTEGER NOT NULL,
        duration_ms INTEGER NOT NULL,
        cleared INTEGER NOT NULL CHECK (cleared IN (0, 1)),
        enemies_killed INTEGER NOT NULL,
        graze_count INTEGER NOT NULL,
        lives_remaining INTEGER NOT NULL,
        bombs_used INTEGER NOT NULL
    ))")) {
        message = query.lastError().text();
        db.close();
        return false;
    }
    message.clear();
    return true;
}

// 连接未打开时保留原始故障原因，防止后续查询把它覆盖。
bool DatabaseManager::ready()
{
    if (db.isOpen()) {
        message.clear();
        return true;
    }
    if (message.isEmpty())
        message = QStringLiteral("战绩数据库未打开");
    return false;
}

// 一局只执行一次 INSERT，绑定顺序与列一一对应。
bool DatabaseManager::insert(const GameRecord &record)
{
    if (!ready())
        return false;
    QSqlQuery query(db);
    if (!query.prepare(R"(INSERT INTO game_records
        (played_at, score, duration_ms, cleared, enemies_killed, graze_count, lives_remaining, bombs_used)
        VALUES (?, ?, ?, ?, ?, ?, ?, ?))")) {
        message = query.lastError().text();
        return false;
    }
    query.addBindValue(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"));
    query.addBindValue(record.score);
    query.addBindValue(record.durationMs);
    query.addBindValue(int(record.cleared));
    query.addBindValue(record.kills);
    query.addBindValue(record.graze);
    query.addBindValue(record.lives);
    query.addBindValue(record.bombsUsed);
    if (query.exec())
        return true;
    message = query.lastError().text();
    return false;
}

// 统计全部对局，不随页面筛选变化。空表的 MAX、SUM 用 0 代替 NULL。
GameStats DatabaseManager::stats()
{
    if (!ready())
        return {};
    QSqlQuery query(db);
    if (!query.exec("SELECT COALESCE(MAX(score),0), COALESCE(SUM(cleared),0), "
                    "COUNT(*) FROM game_records") || !query.next()) {
        message = query.lastError().text();
        return {};
    }
    return {query.value(0).toInt(), query.value(1).toInt(), query.value(2).toInt()};
}

// filter 为 -1、0、1，分别表示全部、失败、通关。列名和方向只选固定值。
bool DatabaseManager::load(QSqlQueryModel *model, int filter, bool byScore, bool descending)
{
    if (!ready())
        return false;
    if (!model || filter < -1 || filter > 1) {
        message = QStringLiteral("战绩模型或筛选条件无效");
        return false;
    }
    QString sql = "SELECT played_at, score, duration_ms, cleared, enemies_killed, graze_count "
                  "FROM game_records";
    if (filter != -1)
        sql += " WHERE cleared = ?";
    // 相同分数或同一秒内的多条记录用主键确定顺序。
    const QString order = descending ? " DESC" : " ASC";
    sql += QString(byScore ? " ORDER BY score" : " ORDER BY played_at") + order + ", id" + order;
    QSqlQuery query(db);
    if (query.prepare(sql)) {
        if (filter != -1)
            query.addBindValue(filter);
        if (query.exec()) {
            model->setQuery(std::move(query));
            message = model->lastError().text();
            return !model->lastError().isValid();
        }
    }
    message = query.lastError().text();
    return false;
}
