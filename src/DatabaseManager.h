#pragma once

#include <QSqlDatabase>

class QSqlQueryModel;

// 一次正式结算的数据。主键和游玩时间在入库时生成。
struct GameRecord {
    int score, durationMs;
    bool cleared;
    int kills, graze, lives, bombsUsed;
};

struct GameStats {
    int highScore = 0, clears = 0, total = 0;
};

// 独占一条 SQLite 命名连接。查询模型由界面持有，先于本对象释放。
class DatabaseManager {
public:
    DatabaseManager() = default;
    ~DatabaseManager();
    Q_DISABLE_COPY(DatabaseManager)

    bool open(const QString &path);
    bool insert(const GameRecord &record);
    GameStats stats();
    bool load(QSqlQueryModel *model, int filter, bool byScore, bool descending);
    QString error() const { return message; }

private:
    bool ready();
    QSqlDatabase db;
    QString message;
};
