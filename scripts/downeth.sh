# 1. 清空防火墙 + 禁止内核发送 RST 包（最关键！）
sudo iptables -F
sudo iptables -A OUTPUT -p tcp --tcp-flags RST RST -j DROP

# 2. 删掉 vboxnet0 所有 IP → 内核协议栈“失明”
sudo ip addr flush dev vboxnet0

# 3. 保持网卡 UP → 保证 Wireshark/Scapy 能用
sudo ip link set vboxnet0 up

# 4. 禁止内核处理 ARP
sudo ip link set vboxnet0 arp off

# 5. 关闭反向过滤，避免内核丢包
sudo sysctl -w net.ipv4.conf.vboxnet0.rp_filter=0
