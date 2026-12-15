# 本地战绩与偏好设置

战绩页回答三个问题。玩家总共玩了几局、通关几次、最高分是多少。每次正式结算写一条记录，菜单中途退出、暂停后重开和只浏览战绩页都不会新增记录。游戏只保存结果，关闭后无法从关卡中间继续。

## 1. 数据放在哪里

`src/main.cpp` 设置应用名为 `LunarPhantasm`，将 `QStandardPaths::AppLocalDataLocation` 对应的目录传给主窗口。Windows 常见位置为 `%LOCALAPPDATA%\LunarPhantasm\`。在资源管理器地址栏直接输入该路径即可查看。

| 文件 | 写入时机 | 读取方式 |
| --- | --- | --- |
| `records.sqlite` | 启动时创建目录和表，正式结算时追加 | Qt SQL 的 QSQLITE 驱动 |
| `settings.ini` | 改变设置后调用 `QSettings::sync()` | 窗口初始化时按键读取，缺失项用默认值 |

便携程序中的图片、音频和样式由 `resources.qrc` 编入可执行文件。战绩和设置需要写入，在应用数据目录单独保存。复制游戏文件夹不会一并复制个人战绩。备份时先退出游戏，再复制上述本地数据文件。

## 2. 一张业务表 game_records

建表语句位于 `src/DatabaseManager.cpp` 的 `DatabaseManager::open`。主键以外的字段均声明为 `NOT NULL`。SQLite 可能为自增主键维护内部表 `sqlite_sequence`。

| 字段 | SQLite 类型 | 来源与含义 |
| --- | --- | --- |
| `id` | INTEGER PRIMARY KEY AUTOINCREMENT | SQLite 分配的行号，同时用于解决排序并列 |
| `played_at` | TEXT | 结算时的本地时间，格式为 `yyyy-MM-dd HH:mm:ss` |
| `score` | INTEGER | 最终得分 |
| `duration_ms` | INTEGER | 已执行逻辑帧数乘 1000，再除以 60，取整到毫秒。暂停不走帧 |
| `cleared` | INTEGER | 通关为 1，失败为 0。表中有 `CHECK (cleared IN (0, 1))` |
| `enemies_killed` | INTEGER | 击破数，击败 BOSS 时计入一次 |
| `graze_count` | INTEGER | 获得奖励的擦弹次数 |
| `lives_remaining` | INTEGER | 结算时的剩余生命 |
| `bombs_used` | INTEGER | 初始 3 张符卡减去剩余张数 |

程序采用固定宽度的本地年月日时间字符串，同一时区内可直接按文本排序。系统时钟回拨或切换时区会影响日期排序。若需排查插入顺序，应按 `id` 查询。

## 3. 从结算到列表

1. `MainWindow::advance` 推进一帧。引擎设置 `finished` 后调用 `finishGame`，后者只接受仍处在 `Playing` 的已结束对局。
2. 窗口先用旧的最高分判断是否刷新纪录，再把七项结果封装为 `GameRecord`。用 64 位整数完成帧数到毫秒的乘法。
3. `DatabaseManager::insert` 补上当前时间，调用 `prepare`、八次 `addBindValue` 和一次 `exec`。这是一条独立 INSERT，成功后窗口再读取统计。
4. 窗口切到 `Result`，停止执行游戏更新。防止重复结算的条件在窗口层，两局恰好同分、同时长仍然可以分别保存。数据库本身不按成绩去重。
5. 进入战绩页时，`refreshRecords` 调用 `load`，把已执行的查询移交给 `QSqlQueryModel`。派生类 `RecordModel` 通过 `data` 单独设置时间格式、通关颜色和最高分标记。离开战绩页会清空模型以释放查询，数据行仍在数据库中。

### 查询规则

| 输入 | 行为 |
| --- | --- |
| `filter = -1` | 不加 WHERE，显示全部 |
| `filter = 0 / 1` | 用 `WHERE cleared = ?` 绑定失败或通关 |
| `byScore` | 真值按 `score`，假值按 `played_at` |
| `descending` | 真值降序，假值升序。主键使用相同方向作为第二排序条件 |

查询仅取日期、得分、时长、结果、击破、擦弹六列。值使用参数绑定。列名和排序方向通过固定分支选择，界面不会把任意字符串拼入 SQL。相同最高分的多条记录都会带星标，结算时只有严格大于旧纪录才算新纪录。

统计针对全部对局。通关字段只有 0 和 1，两者求和就得到通关次数。空表的最大值和求和结果会是 NULL，`COALESCE` 负责转为 0。下面的只读查询与程序一致。

```sql
SELECT COALESCE(MAX(score), 0), COALESCE(SUM(cleared), 0), COUNT(*)
FROM game_records;
```

## 4. 设置与故障处理

| INI 键 | 默认值 | 用途 |
| --- | --- | --- |
| `music` | 35 | QAudioOutput 音量，滑块范围 0 到 100 |
| `effects` | 55 | 全部 QSoundEffect 音量，范围同上 |
| `fps` | false | 是否显示帧率 |
| `fullscreen` | false | 是否全屏 |

- 建库前检查父目录和 QSQLITE 插件。若启动时战绩不可用，先确认 `sqldrivers/qsqlite.dll` 是否随程序一起部署，以及应用数据目录是否允许写入。
- SQLite 锁等待设为 500 毫秒。若其他程序长期锁住文件，界面会提示本局未保存。关闭外部写连接后再启动游戏，避免删除已有记录。当前版本没有离线补写队列。
- 查询失败会清空当前模型并保留错误提示。遇到数据库损坏，先退出程序并备份原文件，交由维护者检查。
- `QSettings::status()` 用于检查设置同步结果。若程序显示保存失败，应核对 INI 文件的写权限。
- 本项目使用单机、单进程场景，未实现跨实例实时统计同步、账号隔离、加密、数据库结构迁移或反作弊。

## 5. 如何复验

开发环境启用 `BUILD_TESTING` 并完成编译后，在构建目录运行 `ctest -R DataTest --output-on-failure`。测试用 `QTemporaryDir` 创建中文文件名的临时库，并单独打开 `:memory:` 内存库。覆盖空表、三次写入、销毁再打开、两种筛选、按分数和日期双向排序、无效路径、连接恢复和错误参数。测试期间不会写入正式战绩。界面中的结算和设置行为见[测试报告](TestReport.md)。
