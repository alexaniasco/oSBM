#include "StarThread.hpp"

#include <atomic>
#include "StarFormat.hpp"
#include "StarTime.hpp"

#include <algorithm>
#include <cmath>
#include <mutex>

#if defined(__linux__) && !defined(STAR_SYSTEM_SWITCH)
#include <errno.h>
#include <time.h>
#define STAR_THREAD_ABSOLUTE_SLEEP
#endif

namespace Star {

void Thread::sleepUntil(double monotonicDeadline) {
#ifdef STAR_THREAD_ABSOLUTE_SLEEP
  // Time::monotonicTime() reads CLOCK_MONOTONIC (StarTime_unix.cpp), so the
  // deadline can be handed to the kernel as-is.
  if (!(monotonicDeadline > Time::monotonicTime()))
    return;
  timespec ts;
  double whole = std::floor(monotonicDeadline);
  ts.tv_sec = (time_t)whole;
  ts.tv_nsec = std::clamp<long>((long)((monotonicDeadline - whole) * 1e9), 0, 999999999);
  while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, nullptr) == EINTR) {}
#else
  double remaining = monotonicDeadline - Time::monotonicTime();
  if (remaining > 0.0)
    sleepPrecise((unsigned)std::ceil(remaining * 1000.0));
#endif
}

namespace {
  std::mutex s_frameCriticalMutex;
  std::vector<int> s_frameCriticalTids;
  uint64_t s_frameCriticalGeneration = 0;
}

// Called from the unix thread entry/exit (Android only); see StarThread_unix.cpp.
void registerFrameCriticalThread(int tid, bool add) {
  std::lock_guard<std::mutex> lock(s_frameCriticalMutex);
  auto it = std::find(s_frameCriticalTids.begin(), s_frameCriticalTids.end(), tid);
  if (add && it == s_frameCriticalTids.end())
    s_frameCriticalTids.push_back(tid);
  else if (!add && it != s_frameCriticalTids.end())
    s_frameCriticalTids.erase(it);
  else
    return;
  ++s_frameCriticalGeneration;
}

std::vector<int> Thread::frameCriticalThreadIds(uint64_t* generation) {
  std::lock_guard<std::mutex> lock(s_frameCriticalMutex);
  if (generation)
    *generation = s_frameCriticalGeneration;
  return s_frameCriticalTids;
}

ReadersWriterMutex::ReadersWriterMutex()
  : m_readers(), m_writers(), m_readWaiters(), m_writeWaiters() {}

void ReadersWriterMutex::readLock() {
  MutexLocker locker(m_mutex);
  if (m_writers || m_writeWaiters) {
    m_readWaiters++;
    while (m_writers || m_writeWaiters)
      m_readCond.wait(m_mutex);
    m_readWaiters--;
  }
  m_readers++;
}

bool ReadersWriterMutex::tryReadLock() {
  MutexLocker locker(m_mutex);
  if (m_writers || m_writeWaiters)
    return false;
  m_readers++;
  return true;
}

void ReadersWriterMutex::readUnlock() {
  MutexLocker locker(m_mutex);
  m_readers--;
  if (m_writeWaiters)
    m_writeCond.signal();
}

void ReadersWriterMutex::writeLock() {
  MutexLocker locker(m_mutex);
  if (m_readers || m_writers) {
    m_writeWaiters++;
    while (m_readers || m_writers)
      m_writeCond.wait(m_mutex);
    m_writeWaiters--;
  }
  m_writers = 1;
}

bool ReadersWriterMutex::tryWriteLock() {
  MutexLocker locker(m_mutex);
  if (m_readers || m_writers)
    return false;
  m_writers = 1;
  return true;
}

void ReadersWriterMutex::writeUnlock() {
  MutexLocker locker(m_mutex);
  m_writers = 0;
  if (m_writeWaiters)
    m_writeCond.signal();
  else if (m_readWaiters)
    m_readCond.broadcast();
}

ReadLocker::ReadLocker(ReadersWriterMutex& rwlock, bool startLocked) : m_lock(rwlock), m_locked(false) {
  if (startLocked)
    lock();
}

ReadLocker::~ReadLocker() {
  unlock();
}

void ReadLocker::unlock() {
  if (m_locked)
    m_lock.readUnlock();
  m_locked = false;
}

void ReadLocker::lock() {
  if (!m_locked)
    m_lock.readLock();
  m_locked = true;
}

bool ReadLocker::tryLock() {
  if (!m_locked) {
    m_locked = m_lock.tryReadLock();
    return m_locked;
  }
  return true;
}

WriteLocker::WriteLocker(ReadersWriterMutex& rwlock, bool startLocked) : m_lock(rwlock), m_locked(false) {
  if (startLocked)
    lock();
}

WriteLocker::~WriteLocker() {
  unlock();
}

void WriteLocker::unlock() {
  if (m_locked)
    m_lock.writeUnlock();
  m_locked = false;
}

void WriteLocker::lock() {
  if (!m_locked)
    m_lock.writeLock();
  m_locked = true;
}

bool WriteLocker::tryLock() {
  if (!m_locked) {
    m_locked = m_lock.tryWriteLock();
    return m_locked;
  }
  return true;
}

namespace {
std::atomic<bool> g_applicationSuspended{false};
}

void setApplicationSuspended(bool suspended) {
  g_applicationSuspended.store(suspended, std::memory_order_relaxed);
}

bool applicationSuspended() {
  return g_applicationSuspended.load(std::memory_order_relaxed);
}

}
