[PROMPT]

**任务**　完成功能模块一后，在 `kern/schedule/default_sched.c` 实现 Lab 6 的时间片轮转（Round Robin，RR）调度模块。该文件相对于仓库根目录的路径为 `code/kern/schedule/default_sched.c`。模块负责初始化运行队列、管理可运行进程、选择队首进程，以及在时钟节拍到来时更新当前进程的剩余时间片和重新调度标记。

**操作要求**　必须直接编辑项目中的源文件，在五个 `RR_*` 函数体内的占位处补全实现。占位符写作 `// LAB6: YOUR CODE`。保留已有函数签名、注释及 `default_sched_class` 注册定义。源文件的修改范围限于 `default_sched.c` 中的这五处补全位置。实现前核对模块一是否已初始化进程的 `rq`、`run_link` 和 `time_slice`，以及时钟中断是否已接入 `sched_class_proc_tick(current)`。发现缺失时，依照现有接口补全 RR，并在验证结果中指出缺少的前置项。

**输出要求**　以仓库中的实际定义为准，按下列接口和行为规格完成文件修改。从仓库根目录运行 `make -C code grade`，修复本模块范围内的失败，并简要报告改动和实际评测结果。交付目标是在模块一及工具链就绪的环境中正常编译并通过 `make grade`。

[RELY]

`code/kern/schedule/sched.h` 中的调度类与 RR 使用的队列字段如下。

```c
#define MAX_TIME_SLICE 5

struct sched_class
{
    const char *name;
    void (*init)(struct run_queue *rq);
    void (*enqueue)(struct run_queue *rq, struct proc_struct *proc);
    void (*dequeue)(struct run_queue *rq, struct proc_struct *proc);
    struct proc_struct *(*pick_next)(struct run_queue *rq);
    void (*proc_tick)(struct run_queue *rq, struct proc_struct *proc);
};

struct run_queue
{
    list_entry_t run_list;
    unsigned int proc_num;
    int max_time_slice;
    /* 省略 RR 不使用的字段 */
};
```

`code/kern/process/proc.h` 中与 RR 相关的字段和节点转换宏如下。`run_link` 是嵌入进程结构体的链表节点，`rq` 指向进程当前所在的运行队列。

```c
struct proc_struct
{
    enum proc_state state;
    /* 省略其他字段 */
    volatile bool need_resched;
    /* 省略其他字段 */
    struct run_queue *rq;
    list_entry_t run_link;
    int time_slice;
    /* 省略其他字段 */
};

#define le2proc(le, member) \
    to_struct((le), struct proc_struct, member)
```

- `code/libs/list.h` 提供循环双向链表操作。`list_init(node)` 使节点自环，`list_empty(node)` 可检查该状态。`list_add_before(pos, node)` 把节点插在 `pos` 前，`list_del_init(node)` 移除节点并恢复自环，`list_next(node)` 取后继。`run_list` 是队列哨兵，其后继是队首，其前驱是队尾。
- `code/kern/debug/assert.h` 提供 `assert(x)`，用于在修改状态前检查队列操作的前置条件。
- `code/kern/schedule/sched.c` 中的 `sched_init()` 先设置 `rq->max_time_slice`，再调用队列初始化。`schedule()` 清除当前进程的 `need_resched`，将仍可运行的普通进程放回队尾，再选择并移除队首。队列为空时由 `schedule()` 选择 `idleproc`。通用入队封装跳过 `idleproc`，通用时钟节拍封装对 `idleproc` 直接设置 `need_resched = 1`。
- `code/kern/schedule/default_sched.h` 已声明 `extern struct sched_class default_sched_class;`。

[GUARANTEE]

在目标文件中实现以下五个静态函数，保持签名一致。

```c
static void RR_init(struct run_queue *rq);
static void RR_enqueue(struct run_queue *rq, struct proc_struct *proc);
static void RR_dequeue(struct run_queue *rq, struct proc_struct *proc);
static struct proc_struct *RR_pick_next(struct run_queue *rq);
static void RR_proc_tick(struct run_queue *rq, struct proc_struct *proc);
```

保留现有的 `struct sched_class default_sched_class` 定义，并确认 `.init`、`.enqueue`、`.dequeue`、`.pick_next`、`.proc_tick` 分别绑定上述五个函数，`.name` 为 `"RR_scheduler"`。

[SPECIFICATION]

### `RR_init`

**Pre-Condition**　`rq` 指向待初始化的运行队列，调用方已配置正的 `max_time_slice`。

**Post-Condition**　`run_list` 是合法的空队列，`proc_num` 为 `0`。

**Requirements**　初始化只涉及 `run_list` 和 `proc_num`。后续时间片分配以调用方配置的 `rq->max_time_slice` 为准。

### `RR_enqueue`

**Pre-Condition**　`rq` 已初始化。`proc` 是普通的 `PROC_RUNNABLE` 进程。首次入队前或出队后，`proc->rq` 为 `NULL`，`run_link` 为自环。

**Post-Condition**　合法入队后，进程恰好出现一次，位于队尾，原有进程的相对顺序保持一致。`proc->rq` 指向该队列，`proc_num` 增加 `1`。

**Case 1**　`time_slice` 在 `1` 到 `rq->max_time_slice` 之间（含两端）时，保留有效的剩余时间片。

**Case 2**　`time_slice` 小于等于 `0` 或大于 `rq->max_time_slice` 时，将其重置为 `rq->max_time_slice`。

**Case 3**　若进程已有所属队列或节点已链接，视为违反入队前置条件。在修改链表、所属队列、计数或时间片之前通过断言拒绝该操作，包括向同一队列重复入队和向另一队列重复入队。

**Requirements**　维持 FIFO 顺序，入队为常数时间。由通用封装负责跳过空闲进程。

### `RR_dequeue`

**Pre-Condition**　`rq` 已初始化，`proc` 是要从该队列移除的进程。正常调度时，`proc` 由 `RR_pick_next` 返回。

**Post-Condition**　合法出队后，只有指定进程离开队列，其 `run_link` 恢复自环，`proc->rq` 置为 `NULL`，`proc_num` 减少 `1`。若移除的是最后一个进程，队列恢复为空，计数归零。

**Case 1**　进程属于该队列、节点已链接且计数为正时，完成移除并更新所属队列和计数。

**Case 2**　队列为空、进程已出队或属于其他队列时，在修改状态前通过断言拒绝该操作，防止破坏链表或导致无符号计数下溢。

**Requirements**　出队为常数时间，只改变链表、所属队列和计数。进程的剩余时间片可供后续合法入队继续使用。

### `RR_pick_next`

**Pre-Condition**　`rq` 已初始化，链表与计数一致。

**Post-Condition**　返回队首进程指针或 `NULL`。该查询保持队列和进程状态原样，出队由通用调度框架单独调用。

**Case 1**　队列非空时，将哨兵之后的首个 `run_link` 转换成对应的 `struct proc_struct *` 并返回。

**Case 2**　队列为空时返回 `NULL`，由 `schedule()` 选择空闲进程。

**Requirements**　选择为常数时间，哨兵节点不可作为进程节点转换。

### `RR_proc_tick`

**Pre-Condition**　`rq` 已初始化，`proc` 是收到本次时钟节拍的当前普通进程。当前进程在被选中时已经出队，时钟节拍更新无需依赖 `proc->rq`。`idleproc` 的节拍由通用封装处理。

**Post-Condition**　本次节拍消耗至多一个单位的时间片，更新后的剩余时间片大于等于 `0`。耗尽时设置 `need_resched = 1`，时间片仍有剩余时保留已有的重新调度标记。

**Case 1**　`time_slice > 1` 时减 `1`，保留 `need_resched` 的原值。

**Case 2**　`time_slice == 1` 时将其减为 `0`，并设置 `need_resched = 1`。

**Case 3**　`time_slice <= 0` 时将其规范为 `0`，并设置 `need_resched = 1`。后续节拍维持这一状态，直到框架重新调度。

**Requirements**　只更新当前进程的时间片和重新调度标记。框架在适当时机完成切换，本回调无需操作运行队列或调用 `schedule()`。
