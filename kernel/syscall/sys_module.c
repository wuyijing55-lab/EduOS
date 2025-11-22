/*
 * sys_module.c - 模块相关系统调用
 * 
 * 实现 insmod、rmmod、lsmod 等系统调用
 */

#include <module.h>
#include <kernel.h>
#include <string.h>
#include <mm/kmalloc.h>
#include <mm/uaccess.h>
#include <errno.h>

/**
 * sys_insmod - 加载内核模块
 * @param module_data: 模块数据（用户空间指针）
 * @param size: 数据大小
 * @return: 成功返回0，失败返回负数错误码
 */
int sys_insmod(const void *module_data, size_t size)
{
    if (!module_data || size == 0) {
        return -EINVAL;
    }
    
    /* 检查用户空间指针 */
    if (!is_user_buffer(module_data, size)) {
        return -EFAULT;
    }
    
    /* 分配内核缓冲区 */
    void *kernel_buf = kmalloc(size);
    if (!kernel_buf) {
        kprintf("[insmod] Failed to allocate %zu bytes\n", size);
        return -ENOMEM;
    }
    
    /* 从用户空间复制数据 */
    if (copy_from_user(kernel_buf, module_data, size) < 0) {
        kfree(kernel_buf);
        return -EFAULT;
    }
    
    /* 加载模块 */
    struct module *mod = module_load(kernel_buf, size);
    
    /* 释放临时缓冲区 */
    kfree(kernel_buf);
    
    if (!mod) {
        kprintf("[insmod] Failed to load module\n");
        return -ENOEXEC;
    }
    
    kprintf("[insmod] Module loaded: %s\n", mod->name);
    return 0;
}

/**
 * sys_rmmod - 卸载内核模块
 * @param name: 模块名称（用户空间指针）
 * @return: 成功返回0，失败返回负数错误码
 */
int sys_rmmod(const char *name)
{
    if (!name) {
        return -EINVAL;
    }
    
    /* 检查用户空间指针 */
    if (!is_user_buffer(name, 64)) {
        return -EFAULT;
    }
    
    /* 复制模块名称 */
    char kernel_name[64];
    if (copy_from_user(kernel_name, name, sizeof(kernel_name)) < 0) {
        return -EFAULT;
    }
    kernel_name[sizeof(kernel_name) - 1] = '\0';
    
    /* 查找模块 */
    struct module *mod = module_find_by_name(kernel_name);
    if (!mod) {
        kprintf("[rmmod] Module not found: %s\n", kernel_name);
        return -ENOENT;
    }
    
    /* 卸载模块 */
    int ret = module_unload(mod);
    if (ret < 0) {
        kprintf("[rmmod] Failed to unload module: %s (error %d)\n", 
                kernel_name, ret);
        return ret;
    }
    
    kprintf("[rmmod] Module unloaded: %s\n", kernel_name);
    return 0;
}

/**
 * sys_lsmod - 列出已加载的模块
 * @param buf: 输出缓冲区（用户空间指针）
 * @param size: 缓冲区大小
 * @return: 成功返回写入的字节数，失败返回负数错误码
 */
int sys_lsmod(char *buf, size_t size)
{
    if (!buf || size == 0) {
        return -EINVAL;
    }
    
    /* 检查用户空间指针 */
    if (!is_user_buffer(buf, size)) {
        return -EFAULT;
    }
    
    /* 分配内核缓冲区 */
    char *kernel_buf = kmalloc(size);
    if (!kernel_buf) {
        return -ENOMEM;
    }
    
    /* 列出所有模块 */
    int ret = module_list_all(kernel_buf, size);
    
    /* 复制到用户空间 */
    if (ret > 0) {
        if (copy_to_user(buf, kernel_buf, ret) < 0) {
            ret = -EFAULT;
        }
    }
    
    kfree(kernel_buf);
    return ret;
}

/**
 * sys_modinfo - 获取模块信息
 * @param name: 模块名称（用户空间指针）
 * @param buf: 输出缓冲区（用户空间指针）
 * @param size: 缓冲区大小
 * @return: 成功返回写入的字节数，失败返回负数错误码
 */
int sys_modinfo(const char *name, char *buf, size_t size)
{
    if (!name || !buf || size == 0) {
        return -EINVAL;
    }
    
    /* 检查用户空间指针 */
    if (!is_user_buffer(name, 64) || !is_user_buffer(buf, size)) {
        return -EFAULT;
    }
    
    /* 复制模块名称 */
    char kernel_name[64];
    if (copy_from_user(kernel_name, name, sizeof(kernel_name)) < 0) {
        return -EFAULT;
    }
    kernel_name[sizeof(kernel_name) - 1] = '\0';
    
    /* 查找模块 */
    struct module *mod = module_find_by_name(kernel_name);
    if (!mod) {
        return -ENOENT;
    }
    
    /* 分配内核缓冲区 */
    char *kernel_buf = kmalloc(size);
    if (!kernel_buf) {
        return -ENOMEM;
    }
    
    /* 格式化模块信息 */
    int written = snprintf(kernel_buf, size,
        "filename:    %s\n"
        "description: %s\n"
        "author:      %s\n"
        "license:     %s\n"
        "version:     %s\n"
        "size:        %u\n"
        "refcnt:      %u\n"
        "state:       %s\n",
        mod->name,
        mod->description ? mod->description : "(none)",
        mod->author ? mod->author : "(none)",
        mod->license ? mod->license : "(none)",
        mod->version ? mod->version : "(none)",
        mod->core_size,
        mod->refcnt,
        mod->state == MODULE_STATE_LIVE ? "Live" :
        mod->state == MODULE_STATE_COMING ? "Coming" :
        mod->state == MODULE_STATE_GOING ? "Going" : "Unknown");
    
    /* 复制到用户空间 */
    int ret = written;
    if (written > 0 && (size_t)written < size) {
        if (copy_to_user(buf, kernel_buf, written) < 0) {
            ret = -EFAULT;
        }
    } else {
        ret = -ENOMEM;
    }
    
    kfree(kernel_buf);
    return ret;
}

