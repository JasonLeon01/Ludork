#include <PersistentStorage.hpp>
#include <Utf8Path.hpp>

#include <stdexcept>
#ifdef __EMSCRIPTEN__
#include "BrowserStorageGuard.hpp"
#include <emscripten.h>

// clang-format off
EM_JS(int, ludorkTryLockStorage, (), {
    const storage = Module['ludorkStorage'] ||= {
        mounts: new Set(),
        waiters: null,
        retry: false,
        async sync(populate) {
            // FS.syncfs calls its callback on the first error, while other mounts
            // can still be restoring files or writing transactions.
            const mounts = FS.getMounts(FS.root.mount).filter(mount => mount.type.syncfs);
            const results = await Promise.allSettled(mounts.map(mount =>
                new Promise((resolve, reject) => {
                    mount.type.syncfs(mount, populate, error => {
                        if (!error) return resolve();
                        // IDBFS may report a failed request before its transaction
                        // finishes dispatching callbacks. Wait before rollback/unmount.
                        const db = mount.type === IDBFS && IDBFS.dbs[mount.mountpoint];
                        if (!db) return reject(error);
                        try {
                            const last = db.transaction('FILE_DATA', 'readonly');
                            last.oncomplete = last.onabort = () => reject(error);
                            last.objectStore('FILE_DATA').getKey(mount.mountpoint);
                        } catch {
                            reject(error);
                        }
                    });
                })));
            const failed = results.find(result => result.status === 'rejected');
            if (!populate) this.retry = !!failed;
            if (failed) throw failed.reason;
        }
    };
    if (storage.waiters) return 0;
    storage.waiters = [];
    return 1;
});

EM_ASYNC_JS(void, ludorkWaitForStorageLock, (), {
    await new Promise(resolve => Module['ludorkStorage'].waiters.push(resolve));
});

EM_JS(void, ludorkUnlockStorage, (), {
    const storage = Module['ludorkStorage'];
    const next = storage.waiters.shift();
    if (next) next();
    else storage.waiters = null;
});

EM_JS(int, ludorkStorageIsReady, (const char* path), {
    const storage = Module['ludorkStorage'];
    return storage && !storage.waiters && storage.mounts.has(UTF8ToString(path)) ? 1 : 0;
});

EM_JS(int, ludorkStorageNeedsRetry, (), { return Module['ludorkStorage'].retry ? 1 : 0; });

EM_ASYNC_JS(int, ludorkRestoreStorage, (const char* path), {
    const directory = UTF8ToString(path);
    const storage = Module['ludorkStorage'];
    const mounted = storage.mounts;
    if (mounted.has(directory)) return 1;
    try {
        if (mounted.size) await storage.sync(false);
        FS.mkdirTree(directory);
        FS.mount(IDBFS, {}, directory);
        try {
            await storage.sync(true);
        } catch (error) {
            FS.unmount(directory);
            throw error;
        }
        mounted.add(directory);
        return 1;
    } catch (error) {
        Module['printErr']('Unable to restore browser storage: ' + error);
        return 0;
    }
});

EM_ASYNC_JS(int, ludorkPersistStorage, (const char* path), {
    const file = UTF8ToString(path);
    const storage = Module['ludorkStorage'];
    if (!Array.from(storage.mounts).some(root => file === root || file.startsWith(root + '/'))) return 1;
    try {
        await storage.sync(false);
        return 1;
    } catch (error) {
        Module['printErr']('Unable to persist browser storage: ' + error);
        return 0;
    }
});

EM_ASYNC_JS(int, ludorkPersistFile, (const char* path), {
    const requested = UTF8ToString(path);
    const storage = Module['ludorkStorage'];
    try {
        const target = FS.lookupPath(requested);
        const root = target.node.mount.mountpoint;
        if (!storage.mounts.has(root)) return 1;
        const file = PATH.normalize(requested);
        let linked = target.path !== file;
        // A parent step can hide a link to a sibling directory.
        for (let i = requested.indexOf('/../'); !linked && i !== -1; i = requested.indexOf('/../', i + 1)) {
            const parent = requested.slice(0, i) || '/';
            linked = FS.lookupPath(parent, {follow: true}).path !== PATH_FS.resolve(parent);
        }
        if (linked) {
            // A symlink along the requested path also needs to survive a reload.
            await storage.sync(false);
            return 1;
        }
        const db = await new Promise((resolve, reject) => {
            IDBFS.getDB(root, (error, value) => error ? reject(error) : resolve(value));
        });
        await new Promise((resolve, reject) => {
            const transaction = db.transaction('FILE_DATA', 'readwrite');
            let failure;
            transaction.oncomplete = () => resolve();
            transaction.onabort = () => reject(failure || transaction.error || new Error('IndexedDB write aborted'));
            try {
                const store = transaction.objectStore('FILE_DATA');
                // A former directory's descendant keys sort between "file/" and "file0".
                store.delete(IDBKeyRange.bound(file + '/', file + '0', false, true));
                // IDBFS stores each file and directory separately. Include parents
                // created since the last full sync, using IDBFS's own record format.
                for (let current = file; current !== root; current = PATH.dirname(current)) {
                    IDBFS.loadLocalEntry(current, (error, entry) => {
                        if (error) throw error;
                        store.put(entry, current);
                    });
                }
            } catch (error) {
                failure = error;
                transaction.abort();
            }
        });
        return 1;
    } catch (error) {
        Module['printErr']('Unable to persist browser file: ' + error);
        return 0;
    }
});
// clang-format on
#endif

namespace ludork::standard {

#ifdef __EMSCRIPTEN__
detail::BrowserStorageGuard::BrowserStorageGuard() {
    if (!ludorkTryLockStorage()) {
        ludorkWaitForStorageLock();
    }
}

detail::BrowserStorageGuard::~BrowserStorageGuard() {
    ludorkUnlockStorage();
}

void detail::BrowserStorageGuard::persistFile(
    const std::filesystem::path& path) const {
    const auto absolute = std::filesystem::absolute(path);
    if (!ludorkPersistFile(pathToUtf8(absolute).c_str())) {
        throw std::runtime_error("Unable to persist browser file: " +
                                 pathToUtf8(path));
    }
}
#endif

void restoreStorage(const std::filesystem::path& directory) {
#ifdef __EMSCRIPTEN__
    const std::string path = pathToUtf8(directory);
    if (ludorkStorageIsReady(path.c_str())) {
        return;
    }
    const detail::BrowserStorageGuard storage;
    if (!ludorkRestoreStorage(path.c_str())) {
        throw std::runtime_error("Unable to restore browser storage: " +
                                 pathToUtf8(directory));
    }
#else
    static_cast<void>(directory);
#endif
}

void persistStorage(const std::filesystem::path& path) {
    persistStorageIfChanged(path, true);
}

void persistStorageIfChanged(const std::filesystem::path& path, bool changed) {
#ifdef __EMSCRIPTEN__
    const detail::BrowserStorageGuard storage;
    if (!changed && !ludorkStorageNeedsRetry()) {
        return;
    }
    const auto absolute = std::filesystem::absolute(path).lexically_normal();
    if (!ludorkPersistStorage(pathToUtf8(absolute).c_str())) {
        throw std::runtime_error("Unable to persist browser storage: " +
                                 pathToUtf8(path));
    }
#else
    static_cast<void>(path);
    static_cast<void>(changed);
#endif
}

}  // namespace ludork::standard
