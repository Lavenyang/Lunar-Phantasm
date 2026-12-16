# 《幻月谭》素材与依赖清单

本版用于校内课设和答辩，源码由小组通过 GitHub 私有仓库管理。游戏角色、标题和配乐独立设计。没有嵌入东方系列的官方贴图、音轨、角色或标志。当前交付没有给项目整体另设公开再分发许可。

## 视觉、字体和声音

| 成品路径 | 名称及制作来源 | 处理与使用条件 |
| --- | --- | --- |
| `assets/backgrounds/menu.jpg` | 《霞染镜湖》金箔山水，内置 OpenAI 图像工具 | 按用户提供的风格参考生成，保留飞鹤、梅花与暮色远山。无人物和预嵌文字，标题与菜单由程序绘制 |
| `assets/backgrounds/stage.jpg` | 《镜湖参道》竹林水面，同一工具 | 纵向夜景，加载时渐变重叠末段与开头，实现滚动衔接 |
| `assets/backgrounds/brocade.jpg` | 《藤紫花锦》花纹底图，同一工具 | 与固定标签、分隔线及标题合成战斗界面衬底，独立于战场与碰撞坐标 |
| `assets/characters/boss.png` | 《月咏·朔夜》原创生成立绘，同一工具 | 透明背景，等比缩至 1024 像素高，用于三次首领登场演出 |
| `assets/characters/player.png`、`guardian.png`、`fairy.png`、`spirit.png` | 生成的四格原创精灵图集，同一工具 | 分别裁成自机、首领、冰晶妖精和狐面灵，透明方图 192 × 192。工程仅保存成品 |
| `assets/icons/moon.png`、`moon.ico` | 项目内绘制的弦月樱花图标 | QPainter 绘制。分别用于 Qt 窗口图标和 Windows 资源。弹丸、符札、法阵、生命和特效见 `src/GameWidget.cpp` |
| `assets/fonts/title.ttf` | [Ma Shan Zheng](https://github.com/googlefonts/mashanzheng)，© 2018 The Ma Shan Zheng Project Authors | [Google Fonts](https://fonts.google.com/specimen/Ma+Shan+Zheng) 按使用文字返回的子集。SIL Open Font License 1.1，附[完整许可](assets/fonts/OFL.txt)。运行包副本在 `licenses/OFL.txt` |
| 系统字族 | Bookman Old Style、Georgia、Cambria、Times New Roman、Microsoft YaHei、KaiTi | 按目标系统已有字族选择备用字体，未捆绑 Windows 或 Office 字体文件 |
| `assets/audio/bgm/{menu,stage,boss}.mp3` | 《雾渡参道》《风铃逐夜》《盈月星祀》 | 为本项目编排旋律，见 [compose.py](tools/compose.py)。由振荡器、包络和噪声合成，用 FFmpeg 离线编码。没有截取第三方音源 |
| `assets/audio/sfx/*.wav` | 选择、确认、射击、命中、击破、受击、擦弹、符卡、切换、通关 | 同一脚本生成十段短音效。游戏运行只需要编入 QRC 的成品 |

图像提示词和实际使用的工具记录在[原画生成记录](docs/ArtPrompts.md)。生成素材没有第三方图库下载页，未将它们标为 CC0。对比过 [Void dancer 的弹幕包](https://void-dancer.itch.io/danmaku-sprite) 等候选素材，最终采用程序绘制以便展示 QPainter 的路径、渐变和缓存。未将候选资源放入发行目录。

## 本机运行包所用的动态依赖

- Qt 6.11.2 来自本机 Qt 安装目录。Qt Core、Gui、Widgets、Sql、Network 和 Multimedia 以及 Windows、JPEG、SQLite 和 FFmpeg 插件采用动态链接。参见 [Qt 许可说明](https://doc.qt.io/qt-6/licensing.html)、[第三方组件清单](https://doc.qt.io/qt-6/licenses-used-in-qt.html) 和 [Qt 6.11.2 源码目录](https://download.qt.io/archive/qt/6.11/6.11.2/submodules/)。Qt Test 只参与测试。
- Qt Multimedia 使用配套的 FFmpeg 动态库，运行日志标识 7.1.5、LGPL 2.1 或更新版本。参见 [FFmpeg 声明](https://ffmpeg.org/legal.html) 和 [FFmpeg 源码](https://ffmpeg.org/download.html)。本项目使用 FFmpeg 库播放影音，FFmpeg 及其作者不为本项目背书。
- SQLite 由 QSQLITE 插件提供，见 [SQLite 来源说明](https://sqlite.org/copyright.html)。MinGW 13.1 随程序提供 GCC 运行库、libstdc++ 和 winpthreads。参见 [GCC 运行库例外](https://www.gnu.org/licenses/gcc-exception-3.1.html) 与 [MinGW-w64](https://www.mingw-w64.org/)。
- 运行目录的 `licenses/` 附 GNU LGPL 2.1 和 3、GPL 3、GCC 运行库例外、MinGW-w64 与 winpthreads 声明。程序未静态合并 Qt 或 FFmpeg，用户可以按相应许可替换兼容的动态库。请保留相关版权与许可材料。

当前核对范围为本地校内版本。若改变为公开分发，应针对实际二进制版本另行核对相应源码提供方式、第三方许可、署名以及素材使用范围。
