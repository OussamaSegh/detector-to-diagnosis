// An error-checking mutex: locking it again on the thread that holds it throws instead of
// hanging (PTHREAD_MUTEX_ERRORCHECK), so that a test shows a self-deadlock as a failure.
#pragma once

#include <cerrno>
#include <system_error>

#include <pthread.h>

namespace ex {

class CheckedMutex {
 public:
  CheckedMutex() {
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_ERRORCHECK);
    pthread_mutex_init(&m_, &attr);
    pthread_mutexattr_destroy(&attr);
  }
  ~CheckedMutex() { pthread_mutex_destroy(&m_); }
  CheckedMutex(const CheckedMutex&) = delete;
  CheckedMutex& operator=(const CheckedMutex&) = delete;
  CheckedMutex(CheckedMutex&&) = delete;
  CheckedMutex& operator=(CheckedMutex&&) = delete;

  void lock() {
    if (const int e = pthread_mutex_lock(&m_); e != 0) {
      throw std::system_error{e, std::generic_category(), "lock"};  // EDEADLK: already ours
    }
  }
  void unlock() { pthread_mutex_unlock(&m_); }

 private:
  pthread_mutex_t m_{};
};

}  // namespace ex
