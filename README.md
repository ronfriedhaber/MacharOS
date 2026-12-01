# ZZOS

An educational experiment in X86_64 operating system development.
Main thread right now is KeyValueStore-As-Kernel. A KV Store which has it's own dedicated minikernel, with persistence.

# Components
* Bootloader - standard legacy BIOS, responsible for E820 Available memory access, setting up the environment, zeroing segment registers and getting to longmode.
* PCI - procedures to communicate with the PCI bus, based on OsDev documentation.
* NVME - Simple NVME Driver, Can be vastly improved
* KvStore - "Application Layer", kv store, which is E820 and non-volatile storage aware, hand crafted for the bare environment. Can improve, espically regarding algorithms.
* ENet - work in process PCI Intel Ethernet driver
* lwIP - embedded TCP/IP stack connected to ENet.
* serverd - expose tcp server to talk with store
* devshell - self-explanatory.

