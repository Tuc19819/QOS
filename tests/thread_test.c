#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include <qos/kernel/object_table.h>
#include <qos/kernel/thread.h>

void
qos_sched_thread_ready(qos_sched_thread_t *thread)
{
    (void)thread;
}

static void
test_thread_entry(void)
{
}

static void
test_thread_create_kernel(void)
{
    qos_thread_t *thread;
    qos_kernel_object_t *object;

    qos_object_table_init();
    qos_thread_table_init();

    assert(qos_thread_create_kernel(test_thread_entry,
        QOS_SCHED_BAND_INTERACTIVE, &thread) == QOS_OK);
    assert(thread != NULL);
    assert(thread->object_id != 0);
    assert(thread->sched.thread_id == thread->object_id);
    assert(thread->sched.priority_band == QOS_SCHED_BAND_INTERACTIVE);
    assert(thread->sched.ctx.rsp != 0);

    assert(qos_object_lookup(thread->object_id, &object) == QOS_OK);
    assert(object->info.type == QOS_OBJECT_THREAD);
    assert(object->payload == thread);
}

static void
test_thread_from_sched(void)
{
    qos_thread_t *thread;

    qos_object_table_init();
    qos_thread_table_init();

    assert(qos_thread_create_kernel(test_thread_entry,
        QOS_SCHED_BAND_TIMESHARE, &thread) == QOS_OK);
    assert(qos_thread_from_sched(&thread->sched) == thread);
}

int
main(void)
{
    test_thread_create_kernel();
    test_thread_from_sched();
    puts("thread_test: ok");
    return 0;
}
