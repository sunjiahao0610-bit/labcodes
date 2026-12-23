[PROMPT]

**任务**：修改文件 `kern/schedule/default_sched_stride.c` 和 `kern/schedule/sched.c`，完成基于优先队列（斜堆）的 Stride Scheduling 调度算法模块，并将其接入系统调度框架。其中：
- `kern/schedule/default_sched_stride.c`：定义 `BIG_STRIDE` 常量，补全或完善 Stride 调度器所需的 6 个核心函数及 `stride_sched_class` 调度类定义；
- `kern/schedule/sched.c`：修改 `sched_init()` 函数，将当前激活的调度类切换为 `stride_sched_class`。

**操作要求**：你必须在项目中修改实际文件，而不是仅展示代码。保留文件中的现有代码结构、头文件引用与注释，仅在 `kern/schedule/default_sched_stride.c` 中标注 `/* LAB6 CHALLENGE 1: YOUR CODE */` 的位置补全实现，并在 `kern/schedule/sched.c` 的 `sched_init()` 中切换调度类。不要删除既有逻辑，不要修改任何头文件中的公开结构体定义和函数声明，也不要改动 `sched.c` 中除调度类选择之外的其他逻辑。

**输出要求**：直接进行文件操作，严格依据下面 `[RELY]`、`[GUARANTEE]`、`[SPECIFICATION]` 中提供的工程真实上下文和行为规格完成实现，不要引入无关功能。

[RELY]
```c
// 宏定义（来自 kern/schedule/default_sched_stride.c、kern/schedule/sched.h、kern/process/proc.h）
#define USE_SKEW_HEAP 1
#define MAX_TIME_SLICE 5
#define le2proc(le, member) to_struct((le), struct proc_struct, member)

// 数据结构（仅列出与 Stride 调度直接相关的字段）
// 来自 kern/schedule/sched.h
struct sched_class {
    const char *name;
    void (*init)(struct run_queue *rq);
    void (*enqueue)(struct run_queue *rq, struct proc_struct *proc);
    void (*dequeue)(struct run_queue *rq, struct proc_struct *proc);
    struct proc_struct *(*pick_next)(struct run_queue *rq);
    void (*proc_tick)(struct run_queue *rq, struct proc_struct *proc);
};

struct run_queue {
    list_entry_t run_list;
    unsigned int proc_num;
    int max_time_slice;
    skew_heap_entry_t *lab6_run_pool;
};

// 来自 kern/process/proc.h
struct proc_struct {
    // ... 其余无关字段省略
    volatile bool need_resched;
    struct run_queue *rq;
    list_entry_t run_link;
    int time_slice;
    skew_heap_entry_t lab6_run_pool;
    uint32_t lab6_stride;
    uint32_t lab6_priority;
};

// 来自 libs/skew_heap.h
struct skew_heap_entry {
    struct skew_heap_entry *parent, *left, *right;
};
typedef struct skew_heap_entry skew_heap_entry_t;
typedef int (*compare_f)(void *a, void *b);

// 外部调度类声明（来自 kern/schedule/default_sched.h）
extern struct sched_class default_sched_class;
extern struct sched_class stride_sched_class;

// 可用函数
// 来自 libs/skew_heap.h（注意：skew_heap_merge 内部判断条件为 comp(a, b) == -1）
static inline void skew_heap_init(skew_heap_entry_t *a);
static inline skew_heap_entry_t *skew_heap_insert(skew_heap_entry_t *a, skew_heap_entry_t *b, compare_f comp);
static inline skew_heap_entry_t *skew_heap_remove(skew_heap_entry_t *a, skew_heap_entry_t *b, compare_f comp);

// 来自 libs/list.h
static inline void list_init(list_entry_t *elm);

// 来自 kern/debug/assert.h
// assert(expr)
```

[GUARANTEE]
必须在 `kern/schedule/default_sched_stride.c` 中实现或确认完整的主要接口：
```c
#define BIG_STRIDE 0x7FFFFFFF

static int proc_stride_comp_f(void *a, void *b);
static void stride_init(struct run_queue *rq);
static void stride_enqueue(struct run_queue *rq, struct proc_struct *proc);
static void stride_dequeue(struct run_queue *rq, struct proc_struct *proc);
static struct proc_struct *stride_pick_next(struct run_queue *rq);
static void stride_proc_tick(struct run_queue *rq, struct proc_struct *proc);

struct sched_class stride_sched_class;
```

必须在 `kern/schedule/sched.c` 中修改的接口：
```c
void sched_init(void); // 将当前调度类从 &default_sched_class 切换为 &stride_sched_class
```

你可以根据需要添加：
- 模块内部辅助函数（必须设为 `static`）
- 模块内部使用的宏定义或静态变量（不得改变任何公开接口）

[SPECIFICATION]

## proc_stride_comp_f
**Pre-Condition**:
- 参数 `a` 和 `b` 均指向某个有效 `proc_struct` 内的 `lab6_run_pool` 成员，且任意两个可运行进程的真实 `stride` 差值不超过 `BIG_STRIDE`（即 32 位有符号整数的最大正值）。

**Post-Condition**:
- 返回一个三值比较结果（`-1`、`0` 或 `1`），准确反映 `a` 与 `b` 对应进程的逻辑 `stride` 大小关系，且不修改两个进程的任何状态。

**Case 1**:
- 当 `a` 对应进程的逻辑 `stride` 小于 `b` 对应进程时，返回 `-1`。

**Case 2**:
- 当 `a` 与 `b` 对应进程的逻辑 `stride` 相等时，返回 `0`。

**Case 3**:
- 当 `a` 对应进程的逻辑 `stride` 大于 `b` 对应进程时，返回 `1`。

**Requirements**:
- 必须正确处理 32 位无符号整数溢出回绕问题：通过计算两个无符号 `lab6_stride` 的差值并按 32 位有符号整数解释其正负，来判定逻辑先后顺序。
- 必须严格返回 `-1`、`0`、`1`（因为斜堆内部合并逻辑显式判断 `comp(a, b) == -1`，不能直接返回任意负数）。

## stride_init
**Pre-Condition**:
- 参数 `rq` 为有效的运行队列指针，其 `max_time_slice` 已由调用者设定。

**Post-Condition**:
- 运行队列处于干净的空队列状态：`run_list` 被初始化为空链表，优先队列根指针 `lab6_run_pool` 为 `NULL`，就绪进程计数 `proc_num` 为 `0`，且不破坏已设置的 `max_time_slice`。

## stride_enqueue
**Pre-Condition**:
- 参数 `rq` 和 `proc` 均非空，`proc` 为待加入就绪队列的可运行进程，且当前尚未位于该优先队列中。

**Post-Condition**:
- `proc` 已被插入以 `rq->lab6_run_pool` 为根的最小斜堆中，堆顶指针更新为插入后的新根；`proc->rq` 指向 `rq`；`rq->proc_num` 递增 1；`proc->time_slice` 处于合法的正时间片范围内。

**Case 1**:
- 当 `proc->time_slice` 为 0 或大于 `rq->max_time_slice` 时，将其重置为 `rq->max_time_slice`，再完成入队与状态同步。

**Case 2**:
- 当 `proc->time_slice` 已经处于 `(0, rq->max_time_slice]` 范围内时，保留其剩余时间片并完成入队与状态同步。

**Requirements**:
- 在 `USE_SKEW_HEAP` 启用的前提下使用斜堆维护优先队列，确保 `rq->lab6_run_pool`、`proc->rq` 和 `rq->proc_num` 始终保持一致。

## stride_dequeue
**Pre-Condition**:
- 参数 `rq` 和 `proc` 均非空，`proc` 当前位于 `rq` 对应的就绪优先队列中，且 `proc->rq == rq`、`rq->proc_num > 0`。

**Post-Condition**:
- `proc` 已从优先队列中移除，堆顶指针 `rq->lab6_run_pool` 更新为删除后的新根（若队列变空则为 `NULL`），且 `rq->proc_num` 递减 1。

**Requirements**:
- 应使用断言检查进程所属队列及计数合法性，避免对空队列或错误队列执行删除操作。

## stride_pick_next
**Pre-Condition**:
- 参数 `rq` 为有效的运行队列指针，其内部斜堆满足最小堆性质（堆顶对应 `stride` 最小的进程）。

**Post-Condition**:
- 返回当前 `stride` 最小的就绪进程指针（若队列为空则返回 `NULL`）；若选中了有效进程，该进程的 `lab6_stride` 已按其优先级增加一个步长。

**Case 1**:
- 当运行队列为空（`rq->lab6_run_pool == NULL`）时，直接返回 `NULL`，不修改任何队列状态。

**Case 2**:
- 当运行队列非空且选中进程的 `lab6_priority != 0` 时，取出堆顶对应的进程，将其 `lab6_stride` 增加 `BIG_STRIDE / proc->lab6_priority`，然后返回该进程指针。

**Case 3**:
- 当运行队列非空但选中进程的 `lab6_priority == 0` 时，为防止除零异常，将其 `lab6_stride` 增加 `BIG_STRIDE`（等效于优先级为 1），然后返回该进程指针。

**Requirements**:
- 本函数只负责选出下一进程并更新其 `stride`，不负责将该进程从优先队列中移除（出队由外层通用调度框架 `schedule()` 在之后调用 `dequeue` 完成）。

## stride_proc_tick
**Pre-Condition**:
- 参数 `rq` 为有效运行队列指针，`proc` 为当前正在 CPU 上运行的非空闲进程。

**Post-Condition**:
- 进程的剩余时间片正确递减；当时间片耗尽时，进程的重新调度标记 `need_resched` 被置为 `1`。

**Case 1**:
- 当 `proc->time_slice > 0` 时，将其减 1；若递减后 `proc->time_slice == 0`，将 `proc->need_resched` 置为 `1`。

**Case 2**:
- 当 `proc->time_slice == 0` 时，直接将 `proc->need_resched` 置为 `1`。

## stride_sched_class
**Pre-Condition**:
- 上述 5 个调度接口函数均已定义完成。

**Post-Condition**:
- 定义全局结构体 `struct sched_class stride_sched_class`，将其名称设为 `"stride_scheduler"`，并将 `init`、`enqueue`、`dequeue`、`pick_next`、`proc_tick` 分别绑定到对应的 `stride_*` 函数。

## sched_init (kern/schedule/sched.c)
**Pre-Condition**:
- `stride_sched_class` 已通过 `default_sched.h` 对外声明。

**Post-Condition**:
- `sched_init()` 将全局调度类指针 `sched_class` 指向 `&stride_sched_class`，随后按原有流程完成运行队列初始化并打印调度类名称，使系统实际启用 Stride 调度器而非默认的 RR 调度器。