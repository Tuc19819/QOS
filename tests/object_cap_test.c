#include <assert.h>
#include <stdio.h>
#include <stdint.h>

#include <qos/kernel/area.h>
#include <qos/kernel/object_table.h>
#include <qos/kernel/pmem.h>
#include <qos/kernel/port.h>
#include <qos/kernel/store.h>
#include <qos/syscalls.h>

/* One page of physical memory for area_create to consume. */
static uint8_t g_phys_page[4096] __attribute__((aligned(4096)));

static void
test_object_and_cap_tables(void)
{
    qos_object_id_t object_id = 0;
    qos_cap_t cap = 0;
    qos_kernel_object_t *object = NULL;
    qos_kernel_cap_entry_t *entry = NULL;

    qos_object_table_init();
    qos_cap_table_init();

    assert(qos_object_alloc(QOS_OBJECT_CELL, 0, &object_id) == QOS_OK);
    assert(object_id != 0);
    assert(qos_object_lookup(object_id, &object) == QOS_OK);
    assert(object->info.type == QOS_OBJECT_CELL);

    assert(qos_cap_alloc(QOS_OBJECT_CELL, object_id,
        QOS_RIGHT_INSPECT | QOS_RIGHT_DELEGATE, &cap) == QOS_OK);
    assert(cap != 0);
    assert(qos_cap_lookup(cap, &entry) == QOS_OK);
    assert(entry->info.target_id == object_id);
}

static void
test_syscall_surface_scaffold(void)
{
    qos_port_create_args_t port_args = {0};
    qos_area_create_args_t area_args = {0};
    qos_store_create_args_t store_args = {0};
    qos_object_info_t object_info = {0};
    qos_cap_info_t cap_info = {0};
    qos_status_t status;

    qos_object_table_init();
    qos_cap_table_init();
    qos_port_table_init();
    qos_pmem_test_reset();
    qos_pmem_add_range((uintptr_t)g_phys_page, 1);
    qos_area_table_init();
    qos_store_table_init();

    port_args.queue_depth = 8;
    status = qos_sys_port_create(&port_args);
    assert(status == QOS_OK);
    assert(port_args.out_port != 0);

    status = qos_sys_obj_identify(port_args.out_port, &object_info);
    assert(status == QOS_OK);
    assert(object_info.type == QOS_OBJECT_PORT);

    status = qos_sys_cap_query(port_args.out_port, &cap_info);
    assert(status == QOS_OK);
    assert(cap_info.target_type == QOS_OBJECT_PORT);

    area_args.size = 4096;
    area_args.protection_flags = QOS_RIGHT_READ | QOS_RIGHT_WRITE;
    area_args.mapping_flags = 0;
    status = qos_sys_area_create(&area_args);
    assert(status == QOS_OK);
    assert(area_args.out_area != 0);

    store_args.flags = 0;
    status = qos_sys_store_create(&store_args);
    assert(status == QOS_OK);
    assert(store_args.out_store != 0);
}

int
main(void)
{
    test_object_and_cap_tables();
    test_syscall_surface_scaffold();
    puts("object_cap_test: ok");
    return 0;
}
