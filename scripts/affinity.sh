#!/bin/bash

# 检查是否传入了足够的参数
if [ $# -lt 2 ]; then
    echo "错误: 需要两个参数"
    echo "用法: $0 <IRQ号> <CPU位掩码>"
    echo "示例: $0 45 f"
    exit 1
fi

# 接收参数
# arg1: IRQ 号 (例如 45)
IRQ_ID=$1
# arg2: CPU 位掩码 (例如 f, 1, 3)
CPU_MASK=$2

# 定义目标文件路径
AFFINITY_FILE="/proc/irq/${IRQ_ID}/smp_affinity"

# 检查 IRQ 文件是否存在
if [ ! -f "$AFFINITY_FILE" ]; then
    echo "错误: 找不到 IRQ 文件: $AFFINITY_FILE"
    echo "请检查 IRQ 号 $IRQ_ID 是否正确 (可以通过 cat /proc/interrupts 查看)"
    exit 1
fi

# 执行命令
# 使用 echo 将 arg2 的内容写入到 arg1 对应的文件中
echo "正在将 IRQ $IRQ_ID 绑定到 CPU 掩码 $CPU_MASK ..."
echo $CPU_MASK > $AFFINITY_FILE

# 检查上一条命令是否执行成功
if [ $? -eq 0 ]; then
    echo "成功: 绑定完成"
    # 验证一下结果
    echo "当前配置为: $(cat $AFFINITY_FILE)"
else
    echo "失败: 写入文件时出错，请确保使用了 sudo 权限"
    exit 1
fi