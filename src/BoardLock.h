#pragma once

#include <QString>

// 跨进程板卡互斥锁：GUI 与 MCP 共用同一锁文件协议，
// 防止两个进程同时操作 djtgcfg 抢占板卡。
namespace BoardLock {

QString lockPath();
bool tryAcquire(QString *err); // 非阻塞；锁被占用或陈旧（>120s）时清理重试一次
void release();              // 仅释放本进程持有的锁

}