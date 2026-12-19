// Threads, mutexes and condition variables.
// PS4: kernel pthreads, so the stack size can be chosen (libSceHttp fails with
// ORBIS_HTTP_ERROR_INSUFFICIENT_STACKSIZE on small stacks; 1 MiB is proven).
// Switch: newlib pthreads, with the same explicit stack size (libcurl's TLS and
// the decoder both need more than the newlib default).
// Desktop: the standard library.
#pragma once

#include <cstddef>

#if defined(STREMIO_PS4)
#include <stdint.h>
#include <orbis/libkernel.h>
#elif defined(PRISM_SWITCH)
#include <pthread.h>
#include <unistd.h>
#else
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#endif

namespace threads {

#if defined(STREMIO_PS4)

class Mutex {
public:
	Mutex() { scePthreadMutexInit(&m_, nullptr, "stremio"); }
	~Mutex() { scePthreadMutexDestroy(&m_); }
	void lock() { scePthreadMutexLock(&m_); }
	void unlock() { scePthreadMutexUnlock(&m_); }
	OrbisPthreadMutex *native() { return &m_; }

private:
	OrbisPthreadMutex m_;
};

class CondVar {
public:
	CondVar() { scePthreadCondInit(&c_, nullptr, "stremio"); }
	~CondVar() { scePthreadCondDestroy(&c_); }
	void wait(Mutex &m) { scePthreadCondWait(&c_, m.native()); }
	void notify_one() { scePthreadCondSignal(&c_); }
	void notify_all() { scePthreadCondBroadcast(&c_); }

private:
	OrbisPthreadCond c_;
};

inline bool start(void *(*entry)(void *), void *arg, size_t stack_size, const char *name) {
	OrbisPthreadAttr attr;
	scePthreadAttrInit(&attr);
	scePthreadAttrSetstacksize(&attr, stack_size);
	OrbisPthread thread;
	const int rc = scePthreadCreate(&thread, &attr, entry, arg, name);
	scePthreadAttrDestroy(&attr);
	if (rc == 0) scePthreadDetach(thread); // all callers use fire-and-forget workers
	return rc == 0;
}

#elif defined(PRISM_SWITCH)

class Mutex {
public:
	Mutex() { pthread_mutex_init(&m_, nullptr); }
	~Mutex() { pthread_mutex_destroy(&m_); }
	void lock() { pthread_mutex_lock(&m_); }
	void unlock() { pthread_mutex_unlock(&m_); }
	pthread_mutex_t *native() { return &m_; }

private:
	pthread_mutex_t m_;
};

class CondVar {
public:
	CondVar() { pthread_cond_init(&c_, nullptr); }
	~CondVar() { pthread_cond_destroy(&c_); }
	void wait(Mutex &m) { pthread_cond_wait(&c_, m.native()); }
	void notify_one() { pthread_cond_signal(&c_); }
	void notify_all() { pthread_cond_broadcast(&c_); }

private:
	pthread_cond_t c_;
};

inline bool start(void *(*entry)(void *), void *arg, size_t stack_size, const char *name) {
	(void)name;
	pthread_attr_t attr;
	pthread_attr_init(&attr);
	pthread_attr_setstacksize(&attr, stack_size < 512 * 1024 ? 512 * 1024 : stack_size);
	pthread_t thread;
	const int rc = pthread_create(&thread, &attr, entry, arg);
	pthread_attr_destroy(&attr);
	if (rc == 0) pthread_detach(thread);
	return rc == 0;
}

#else

class Mutex {
public:
	void lock() { m_.lock(); }
	void unlock() { m_.unlock(); }
	std::mutex &native() { return m_; }

private:
	std::mutex m_;
};

class CondVar {
public:
	void wait(Mutex &m) {
		std::unique_lock<std::mutex> lock(m.native(), std::adopt_lock);
		c_.wait(lock);
		lock.release(); // the caller still owns the mutex
	}
	void notify_one() { c_.notify_one(); }
	void notify_all() { c_.notify_all(); }

private:
	std::condition_variable c_;
};

inline bool start(void *(*entry)(void *), void *arg, size_t /*stack_size*/, const char * /*name*/) {
	std::thread(entry, arg).detach();
	return true;
}

#endif

// Same sleep unit on every platform, for code shared by the console and PC.
inline void sleep_ms(int ms) {
#if defined(STREMIO_PS4)
	sceKernelUsleep((uint32_t)ms * 1000);
#elif defined(PRISM_SWITCH)
	usleep((useconds_t)ms * 1000);
#else
	std::this_thread::sleep_for(std::chrono::milliseconds(ms));
#endif
}

class Lock {
public:
	explicit Lock(Mutex &m) : m_(m) { m_.lock(); }
	~Lock() { m_.unlock(); }

private:
	Mutex &m_;
};

} // namespace threads
