#pragma once
#include <QObject>
#include <QFutureWatcher>
#include <QPointer>
#include <QtConcurrent/QtConcurrentRun>
#include "../services/dataservice.h"
#include <functional>
class AsyncQuery : public QObject {
  public:
    using Job = std::function<TableData()>;
    using Done = std::function<void(const TableData &)>;
    explicit AsyncQuery(QObject *p = nullptr)
        : QObject(p), watcher(new QFutureWatcher<TableData>(this)) {
        connect(watcher, &QFutureWatcher<TableData>::finished, this, [this]() {
            auto data = watcher->result();
            auto cb = std::move(done);
            auto gen = runningGeneration;
            running = false;
            if (gen == requested && cb) {
                QPointer<AsyncQuery> alive(this);
                cb(data);
                if (!alive)
                    return;
            }
            if (pending) {
                auto job = std::move(pending);
                auto next = std::move(pendingDone);
                start(std::move(job), std::move(next));
            }
        });
    }
    void invalidate() {
        ++requested;
        pending = {};
        pendingDone = {};
    }
    void submit(Job job, Done cb) {
        ++requested;
        if (running) {
            pending = std::move(job);
            pendingDone = std::move(cb);
        } else
            start(std::move(job), std::move(cb));
    }
    bool busy() const {
        return running;
    }

  private:
    void start(Job job, Done cb) {
        running = true;
        runningGeneration = requested;
        done = std::move(cb);
        watcher->setFuture(QtConcurrent::run([job]() {
            try {
                return job();
            } catch (...) {
                return TableData{false, "≤È—Ø“Ï≥££¨«Î÷ÿ ‘°£", {}, {}};
            }
        }));
    }
    QFutureWatcher<TableData> *watcher;
    Job pending;
    Done pendingDone, done;
    quint64 requested = 0, runningGeneration = 0;
    bool running = false;
};
