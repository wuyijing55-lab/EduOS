/*
 * module.c - 内核模块系统核心实现
 * 
 * 实现动态模块加载/卸载功能
 */

#include <module.h>
#include <kernel.h>
#include <string.h>
#include <mm/kmalloc.h>
#include <sync/spinlock.h>
#include <errno.h>

/* 模块链表 */
static LIST_HEAD(module_list);
static struct spinlock module_lock = SPINLOCK_INITIALIZER(module_lock);

/* 内核符号表（由链接器生成）*/
extern struct kernel_symbol __start___ksymtab[];
extern struct kernel_symbol __stop___ksymtab[];

/**
 * 初始化模块系统
 */
void module_init_system(void)
{
    kprintf("[Module] Initializing kernel module system...\n");
    
    /* 计算内核符号数量 */
    uint32_t num_syms = __stop___ksymtab - __start___ksymtab;
    kprintf("[Module] Kernel has %u exported symbols\n", num_syms);
    
    kprintf("[Module] Module system initialized\n");
}

/**
 * 查找内核符号
 */
uint32_t module_find_symbol(const char *name)
{
    if (!name) {
        return 0;
    }
    
    /* 搜索内核符号表 */
    for (struct kernel_symbol *sym = __start___ksymtab; 
         sym < __stop___ksymtab; sym++) {
        if (strcmp(sym->name, name) == 0) {
            return sym->value;
        }
    }
    
    /* 搜索已加载模块的符号 */
    spin_lock(&module_lock);
    struct module *mod;
    list_for_each_entry(mod, &module_list, list) {
        for (uint32_t i = 0; i < mod->num_syms; i++) {
            if (strcmp(mod->syms[i].name, name) == 0) {
                uint32_t value = mod->syms[i].value;
                spin_unlock(&module_lock);
                return value;
            }
        }
    }
    spin_unlock(&module_lock);
    
    return 0;
}

/**
 * 根据名称查找模块
 */
struct module *module_find_by_name(const char *name)
{
    if (!name) {
        return NULL;
    }
    
    spin_lock(&module_lock);
    struct module *mod;
    list_for_each_entry(mod, &module_list, list) {
        if (strcmp(mod->name, name) == 0) {
            spin_unlock(&module_lock);
            return mod;
        }
    }
    spin_unlock(&module_lock);
    
    return NULL;
}

/**
 * 增加模块引用计数
 */
void module_get(struct module *mod)
{
    if (mod) {
        spin_lock(&module_lock);
        mod->refcnt++;
        spin_unlock(&module_lock);
    }
}

/**
 * 减少模块引用计数
 */
void module_put(struct module *mod)
{
    if (mod) {
        spin_lock(&module_lock);
        if (mod->refcnt > 0) {
            mod->refcnt--;
        }
        spin_unlock(&module_lock);
    }
}

/**
 * 列出所有已加载的模块
 */
int module_list_all(char *buf, size_t size)
{
    if (!buf || size == 0) {
        return -EINVAL;
    }
    
    char *ptr = buf;
    size_t remaining = size;
    int written;
    
    /* 标题 */
    written = snprintf(ptr, remaining, 
        "Module                  Size  Used by\n");
    if (written < 0 || (size_t)written >= remaining) {
        return -ENOMEM;
    }
    ptr += written;
    remaining -= written;
    
    /* 列出所有模块 */
    spin_lock(&module_lock);
    struct module *mod;
    list_for_each_entry(mod, &module_list, list) {
        written = snprintf(ptr, remaining,
            "%-20s %8u  %u\n",
            mod->name,
            mod->core_size,
            mod->refcnt);
        
        if (written < 0 || (size_t)written >= remaining) {
            spin_unlock(&module_lock);
            return ptr - buf;
        }
        ptr += written;
        remaining -= written;
    }
    spin_unlock(&module_lock);
    
    return ptr - buf;
}

/**
 * 卸载模块
 */
int module_unload(struct module *mod)
{
    if (!mod) {
        return -EINVAL;
    }
    
    spin_lock(&module_lock);
    
    /* 检查引用计数 */
    if (mod->refcnt > 0) {
        spin_unlock(&module_lock);
        kprintf("[Module] Cannot unload %s: still in use (refcnt=%u)\n",
                mod->name, mod->refcnt);
        return -EBUSY;
    }
    
    /* 检查状态 */
    if (mod->state != MODULE_STATE_LIVE) {
        spin_unlock(&module_lock);
        return -EBUSY;
    }
    
    /* 标记为正在卸载 */
    mod->state = MODULE_STATE_GOING;
    spin_unlock(&module_lock);
    
    kprintf("[Module] Unloading module: %s\n", mod->name);
    
    /* 调用退出函数 */
    if (mod->exit) {
        mod->exit();
    }
    
    /* 从链表中移除 */
    spin_lock(&module_lock);
    list_del(&mod->list);
    spin_unlock(&module_lock);
    
    /* 释放内存 */
    if (mod->module_core) {
        kfree(mod->module_core);
    }
    if (mod->module_init) {
        kfree(mod->module_init);
    }
    if (mod->syms) {
        kfree(mod->syms);
    }
    kfree(mod);
    
    kprintf("[Module] Module unloaded successfully\n");
    return 0;
}

