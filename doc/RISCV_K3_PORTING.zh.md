# RISC-V（进迭时空 K3 pico-ITX）移植说明 —— 给使用本分支的人

分支 `riscv-k3-port`。目标平台：**进迭时空 K3 pico-ITX**（Spacemit K3 pico-ITX，8 个 X100 核 + 8 个 A100 核），
UE 为 OXGRF PCIe SDR。

本文描述的内容**只在 `__riscv` 下编译生效**；x86/ARM 上保持上游原有行为（已用两个架构各编一次 `nr-softmodem` 验证）。

## 1. 编译

```sh
cd cmake_targets
./build_oai --ninja --gNB            # 需要 UE 时再加 --nrUE，射频为 USRP 时加 -w USRP
```

RISC-V 向量（RVV）内核与 A100/TCM 路径都在编译期按 `#if defined(__riscv)` / `__riscv_vector` 选择，无需配置。

`build_oai` 会编译全部目标，其中包含 `nr-softmodem` **运行时加载**的几个库：射频 `liboai_usrpdevif.so`、内核 `libldpc.so` / `libdfts.so`。它们是 `dlopen` 加载的，不是可执行文件的链接依赖，所以**只改这些库里的文件时 `make nr-softmodem` 不会重新链接它们**，必须显式重编对应的库，然后重启 gNB：

```sh
cd cmake_targets/ran_build/build
make nr-softmodem oai_usrpdevif ldpc ldpc_orig dfts coding -j8
```

## 2. 推荐启动命令

```sh
cd cmake_targets/ran_build/build
OAI_USRP_WT_CORE=7 ./nr-softmodem -O ../../../targets/PROJECTS/GENERIC-NR-5GC/CONF/gnb.sa.band78.fr1.106PRB.usrpb210.conf \
               -E --usrp-tx-thread-config 1
```

**所有可调项（含核放置）都来自配置文件的 `k3_tuning` 小节**（见第 4 节）；其中每个键仍可用环境变量/命令行覆盖（第 4 节表格）。

`--usrp-tx-thread-config 1` 打开独立的 USRP 发送线程。有两个核放置设置用环境变量而不用配置文件键——因为它们在解析配置文件**之前**就要用到：

| 变量 | 含义 | K3 上的使用值 |
|---|---|---|
| `OAI_USB_IRQ_CPU` | xhci（USB）中断钉到哪个核（`-1` = 不钉），见第 3 节 | `7` |
| `OAI_USRP_WT_CORE` | 上述 USRP 发送（写）线程绑定的核（`-1` = 不绑），代码内置默认 `7` | `7` |

`OAI_USRP_WT_CORE` 在打开 USRP 时（**早于**配置文件解析）读取，因此不能放进 `k3_tuning`，请留在启动命令里。

A100 译码池的核由 `k3_tuning.fec_a100_core0` 选（见第 4 节），从该核起**隔一个**取核（`8` → cpu8,10,12,14），因为每对 A100 核共用一对 TCM bank，只有近端 bank 快。也可用 `OAI_LDPC_DEC_CORES` 直接给显式核列表。

banked TCM 本身没有单独开关：译码器在哪个 A100 核上跑，就从那个核的**近端 TCM bank 对**里取工作集；若跑在 X100 核（cpu < 8）或那对 bank 已被占用，就退回 128 字节对齐的堆缓冲。也就是说 TCM 恰好只在译码池启用时才用上。`fec_a100 = 4` 时运行中的 gNB 能看到一处 `/dev/tcm` 映射：

```sh
grep tcm /proc/$(pgrep -f 'nr-softmodem -O' | head -1)/maps
```

## 3. 每次开机后的主机设置

有两项只在主机侧、**不属于 `nr-softmodem`**，开机后以 root 跑一次辅助脚本即可：

```sh
sudo ./tools/k3_platform_setup.sh
```

* **必须关掉实时（RT）节流**（`/proc/sys/kernel/sched_rt_runtime_us = -1`）。
  保持默认 95% 预算时，L1 线程每秒会被节流一次。
* **USRP 的 USB（xhci）中断**按 `OAI_USB_IRQ_CPU` 钉核（默认 `7`，`-1` = 不钉）。
  RU 线程池在本板跑 2 号核，两者不能同核。

需要跑在 A100 核（cpu8–15）上的线程，必须在开始干活**之前**把自身 PID 写入 `/proc/set_ai_thread`。

## 4. 配置：每个 K3 参数写在哪里

本分支需要的所有配置都在 gNB 配置文件里，分两处；另外有两个必须在配置文件解析
之前就生效的环境变量：

| 配什么 | 写在哪 |
|---|---|
| 调度器上限、A100 译码池、L1 线程池 | `k3_tuning` —— 本分支新增的小节，写在 gNB 项里（4.1） |
| RU（前传 FEP）线程池 | `ru_config`，即标准的 `RUs` 段；本分支把 `tp_cores` / `num_tp_cores` 换成 `tp_cores_tx` / `tp_cores_rx`（4.2） |
| USRP 写线程用哪个核、USB 中断绑到哪个核 | 环境变量 `OAI_USRP_WT_CORE`、`OAI_USB_IRQ_CPU` —— 见第 2 节（它们在配置文件被解析之前就要读） |

### 4.1 `k3_tuning`

写在 gNB 项里：

```
gNBs = (
{
    ...
    k3_tuning = (
    {
      ul_max_mcs     = 21;
      ul_short_mcs   = -1;
      ul_short_sym   = 4;
      fec_a100       = 4;
      fec_a100_core0 = 8;
      dl_max_mcs     = 27;
      pucch_max      = 8;
      tpool_tx_cores = "1";
      tpool_rx_cores = "5,0";
    }
    );
} );
```

| 键 | 含义 | 默认 | 推荐 |
|---|---|---|---|
| `ul_max_mcs` | 新传上行 MCS 的硬上限（`-1` = 不限制） | `-1` | `21` —— 否则调度器会走进 MCS 22 的瀑布区 |
| `ul_short_mcs` | 短授权上行的单独 MCS 上限（`-1` = 关闭） | `-1` | `-1` |
| `ul_short_sym` | 授权符号数不超过该值即视为"短授权" | `-1` | `4` |
| `fec_a100` | 用于上行 LDPC 译码的 A100 核数量（`0` = 不用） | `-1` | `4`（`cpu8,10,12,14`，每核对应一对 TCM bank） |
| `dl_max_mcs` | 下行 MCS 硬上限（`-1` = 不限制） | `-1` | `27` |
| `pucch_max` | 单个 PUCCH 承载的最大 HARQ-ACK 比特数（`0` = 上游默认 2） | `-1` | `8` |
| `fec_a100_core0` | A100 译码池起始核（8..15），从该核起**隔一个**取核 | `-1` | `8` → cpu8,10,12,14 |
| `tpool_tx_cores` | 跑**下行**链（LDPC 编码、下行符号处理）的 L1 池用核，核列表字符串 | `""` | `"1"` |
| `tpool_rx_cores` | 跑**上行**链（信道估计、解调）的 L1 池用核，核列表字符串 | `""` | `"5,0"` |

除了两个池的核列表，每个键都可以用命令行/环境变量覆盖（`OAI_UL_MAX_MCS`、
`OAI_UL_SHORT_MCS`、`OAI_UL_SHORT_SYM`、`OAI_FEC_A100`、`OAI_DL_MAX_MCS`、
`OAI_PUCCH_MAX`、`OAI_FEC_A100_CORE0`）：**环境变量 > 配置文件 > 上表默认值**。
`tpool_tx_cores` / `tpool_rx_cores` 只从配置文件读，没配就回落到 `--thread-pool`。
该小节可以完全不写，此时启动日志会打印 `No K3 tuning configuration found`。

### 4.2 `ru_config` —— RU 线程池

RU（前传 FEP）池是一个任务池，任务按方向路由：`tp_cores_tx` 列表里的 worker 跑
feptx（下行发送）任务，`tp_cores_rx` 列表里的 worker 跑 fep（上行接收）任务，因此
下行打满也不会把上行 FEP 堵住。每个方向的 worker 数就是这个核列表的长度 —— 上游的
`num_tp_cores` 已经去掉，没有单独的计数键。写在同一个配置文件的 `RUs` 段里：

```
  ru_thread_core = 2;
  tp_cores_tx = (3);           # 下行 FEP（feptx）worker  -> cpu3
  tp_cores_rx = (4,6);         # 上行 FEP（fep）  worker  -> cpu4, cpu6
```

| 键 | 含义 | 推荐 |
|---|---|---|
| `tp_cores_tx` | RU 池里跑**下行** FEP（feptx）任务的核 | `(3)` |
| `tp_cores_rx` | RU 池里跑**上行** FEP（fep）任务的核 | `(4,6)` |
| `ru_thread_core` | `ru_thread` 的核（上游键） | `2` |

### 4.3 三个线程池各占哪些核

本分支一共三个实时线程池，**三者都按方向分离**，这样下行再忙也不会抢走上行要用的
worker：

| 池 | 下行任务 | 上行任务 | 核（K3） | 配在哪 |
|---|---|---|---|---|
| L1 `Tpool_tx` | LDPC 编码、下行符号处理 | — | `1` | `k3_tuning.tpool_tx_cores` |
| L1 `Tpool_rx` | — | 信道估计、解调 | `5,0` | `k3_tuning.tpool_rx_cores` |
| RU 池 | FEP 发送（feptx） | FEP 接收（fep） | `3` / `4,6` | `ru_config.tp_cores_tx` / `tp_cores_rx` |

此外 `ru_thread` 在 `2`，`L1_rx_thread` 在 `0`，`L1_tx_thread` 在 `1`，USRP 写线程在
`5`（`OAI_USRP_WT_CORE`），xhci 中断在 `7`（`OAI_USB_IRQ_CPU`），A100 译码池用
`8,10,12,14`（`k3_tuning.fec_a100_core0`）。两个 L1 池在所有 RISC-V 构建上都存在，
分离没有开关。

