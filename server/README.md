# LunarRelay：双人联机中继服务器

`LunarRelay.java` 是《幻月谭》双人联机使用的轻量 TCP 中继，只做两件事：

1. 按 6 位房间号把两名玩家配对；
2. 配对后把双方的 JSON 行原样互相转发（每帧按键和状态校验值）。

它不需要账号系统，不保存游戏局面，也不保存大模型 API Key。一个房间用完后连接关闭，服务器不落盘。

## 本地编译运行

需要 JDK 17 或更高版本：

```bash
javac -encoding UTF-8 -d classes LunarRelay.java
java -Xms16m -Xmx64m -cp classes LunarRelay 19000
```

Windows 上也可用同样的 JDK 17 命令；仓库的 `NetworkTest` 会自动编译并在回环地址启动它来验证协议。

## 腾讯云部署参考（尚未执行）

目标服务器为腾讯云 CentOS 7 轻量应用服务器，现有 `reconcile` 服务占用 8080，**不要修改它**。下面的操作是新增独立服务，不改变 `/root/reconcile`：

```bash
install -d /root/lunar-relay
cp LunarRelay.java /root/lunar-relay/
/usr/local/java/jdk-17.0.21+9/bin/javac -encoding UTF-8 \
    -d /root/lunar-relay /root/lunar-relay/LunarRelay.java
```

创建 `/etc/systemd/system/lunar-relay.service`：

```ini
[Unit]
Description=Lunar Phantasm 2-player relay
After=network.target

[Service]
Type=simple
WorkingDirectory=/root/lunar-relay
ExecStart=/usr/local/java/jdk-17.0.21+9/bin/java -Xms16m -Xmx64m -cp /root/lunar-relay LunarRelay 19000
Restart=on-failure
RestartSec=3

[Install]
WantedBy=multi-user.target
```

然后：

```bash
systemctl daemon-reload
systemctl enable --now lunar-relay
systemctl status lunar-relay --no-pager
```

网络放行有两层，缺一不可：

1. 服务器 firewalld：`firewall-cmd --permanent --add-port=19000/tcp`，然后 `firewall-cmd --reload`；
2. 腾讯云控制台 → 防火墙/安全组 → 入站规则 → 放行 TCP 19000。

日志：`journalctl -u lunar-relay -f`。

## 注意

- 客户端与服务器使用相同的 JSON 行协议；房间码由服务器生成，服务器重启后已有房间失效。
- 客户端约定端口为 19000/TCP；如果修改服务器端口，需要同步修改客户端。
- 修改防火墙、添加 systemd 服务或复制文件前应先取得服务器所有者确认；部署后先看 `reconcile` 的 8080 是否仍正常，再测试联机。
