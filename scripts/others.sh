sudo modprobe vfio
sudo modprobe vfio-pci

sudo ip link set enp14s0 down
sudo ~/lib/dpdk-25.11/usertools/dpdk-devbind.py --bind=vfio-pci 0000:0e:00.0