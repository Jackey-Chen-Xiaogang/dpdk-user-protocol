# sudo modprobe vfio
# sudo modprobe vfio-pci
sudo modprobe uio_pci_generic

sudo ip link set enp15s0f1 down
sudo ip link set enp15s0f0 down
sudo ~/lib/dpdk-25.11/usertools/dpdk-devbind.py --bind=uio_pci_generic 0000:0f:00.0
# sudo ~/lib/dpdk-25.11/usertools/dpdk-devbind.py --bind=uio_pci_generic 0000:0f:00.1

# sudo ip neigh add 10.0.2.12 lladdr 08:00:27:26:53:e8 dev enp0s3 nud permanent