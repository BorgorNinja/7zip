#include "CoreTypes.h"
#include "CoreInternal.h"

#include <QMutex>
#include <QMutexLocker>
#include <QWaitCondition>

#include <atomic>

namespace SevenZip {
namespace Core {

struct CancelToken::State
{
    std::atomic<bool> cancelled{false};
    std::atomic<bool> paused{false};
    QMutex mutex;
    QWaitCondition cond;
};

CancelToken::CancelToken()
    : d(std::make_shared<State>())
{
}

void CancelToken::cancel()
{
    if (!d)
        return;
    d->cancelled.store(true, std::memory_order_release);
    QMutexLocker locker(&d->mutex);
    d->paused.store(false, std::memory_order_release);
    d->cond.wakeAll();
}

bool CancelToken::isCancelled() const
{
    return d && d->cancelled.load(std::memory_order_acquire);
}

void CancelToken::setPaused(bool paused)
{
    if (!d)
        return;
    QMutexLocker locker(&d->mutex);
    d->paused.store(paused, std::memory_order_release);
    if (!paused)
        d->cond.wakeAll();
}

bool CancelToken::isPaused() const
{
    return d && d->paused.load(std::memory_order_acquire);
}

void CancelToken::waitIfPaused() const
{
    if (!d)
        return;
    if (!d->paused.load(std::memory_order_acquire))
        return;
    QMutexLocker locker(&d->mutex);
    while (d->paused.load(std::memory_order_acquire) &&
           !d->cancelled.load(std::memory_order_acquire))
    {
        d->cond.wait(&d->mutex, 50);
    }
}

void CancelToken::reset()
{
    if (!d)
        return;
    QMutexLocker locker(&d->mutex);
    d->cancelled.store(false, std::memory_order_release);
    d->paused.store(false, std::memory_order_release);
    d->cond.wakeAll();
}

namespace Internal {

bool matchesWildcardMask(const QString &mask, const QString &fileName, Qt::CaseSensitivity cs)
{
    int m = 0;
    int n = 0;
    int starIdx = -1;
    int matchIdx = 0;

    while (n < fileName.size())
    {
        if (m < mask.size())
        {
            const QChar mc = mask.at(m);
            const QChar nc = fileName.at(n);
            const bool charEq = (mc == QLatin1Char('?')) ||
                                (cs == Qt::CaseSensitive ? (mc == nc) : (mc.toCaseFolded() == nc.toCaseFolded()));
            if (charEq)
            {
                ++m;
                ++n;
                continue;
            }
            if (mc == QLatin1Char('*'))
            {
                starIdx = m++;
                matchIdx = n;
                continue;
            }
        }
        if (starIdx != -1)
        {
            m = starIdx + 1;
            n = ++matchIdx;
            continue;
        }
        return false;
    }

    while (m < mask.size() && mask.at(m) == QLatin1Char('*'))
        ++m;

    return m == mask.size();
}

} // namespace Internal

} // namespace Core
} // namespace SevenZip
