if (Module['ludorkH5Mota']) {
    const api = Module['ludorkH5Mota'];
    const clockKey = api.name + '_totalTime';
    const upload = 'https://h5mota.com/games/upload.php';
    const platform = navigator.userAgent;
    let difficulty = {name: '', hard: 0};
    let elapsed = 0;
    let accumulated = 0;
    let pending = 0;
    let since = null;
    let timer = null;
    let serial = 0;
    let request = null;

    async function post(url, body, keepalive = false) {
        const response = await fetch(url, {
            method: 'POST', body, credentials: 'same-origin', redirect: 'error',
            signal: AbortSignal.timeout(15000), keepalive
        });
        if (!response.ok) throw new Error('h5mota request failed');
        return response.json();
    }

    function form(type) {
        const body = new FormData();
        body.set('type', type);
        body.set('name', api.name);
        body.set('platform', platform);
        body.set('hard', difficulty.name);
        body.set('base64', '0');
        return body;
    }

    function current() {
        return elapsed + (since === null ? 0 : performance.now() - since);
    }

    function checkpoint(flush) {
        if (since !== null) {
            const now = performance.now();
            pending += now - since;
            elapsed += now - since;
            since = now;
        }
        const ms = Math.floor(pending);
        if (ms <= 0) return;
        pending -= ms;
        try {
            const stored = Number(localStorage.getItem(clockKey));
            if (Number.isSafeInteger(stored)) accumulated = Math.max(accumulated, stored);
        } catch {}
        accumulated += ms;
        try {
            localStorage.setItem(clockKey, String(accumulated));
        } catch {}
        unsent += ms;
        if (flush || unsent >= 60000) sync();
    }

    let unsent = 0;
    function sync() {
        if (!unsent || location.origin !== 'https://h5mota.com') return;
        unsent = 0;
        const body = new URLSearchParams({data: JSON.stringify({[api.name]: accumulated})});
        post('/user/totalTime.php', body, true).catch(() => {});
    }

    function pause() {
        if (since === null) return;
        checkpoint(true);
        since = null;
        sync();
    }

    function resume() {
        if (timer !== null && since === null && !document.hidden && document.hasFocus()) {
            since = performance.now();
        }
    }

    window.addEventListener('blur', pause);
    window.addEventListener('focus', resume);
    window.addEventListener('pagehide', pause);
    window.addEventListener('pageshow', resume);
    document.addEventListener('visibilitychange', () => document.hidden ? pause() : resume());

    api.end = () => {
        pause();
        clearInterval(timer);
        timer = null;
    };
    api.begin = (newGame, hard, milliseconds) => {
        api.end();
        difficulty = (hard ? api.difficulties.find(d => d.name === hard) : api.difficulties[0])
            || {name: hard, hard: 0};
        elapsed = milliseconds;
        timer = setInterval(() => checkpoint(false), 1000);
        resume();
        if (newGame) {
            const body = form('people');
            body.set('hardCode', String(difficulty.hard));
            post(upload, body).catch(() => {});
        }
    };
    api.playTime = () => Math.floor(current());
    api.submit = fields => {
        // Lua admits a new submission only after completion or cancellation. Late replies update their own entry.
        const body = form('score');
        for (const [key, value] of Object.entries(fields)) body.set(key, String(value));
        body.set('totalTime', String(Math.floor(current() / 1000)));
        const entry = {id: ++serial, state: 0};
        request = entry;
        post(upload, body).then(result => {
            entry.state = typeof result?.code !== 'number' ? 3 : result.code === 0 ? 1 : 2;
        }).catch(() => { entry.state = 3; });
        return entry.id;
    };
    api.poll = id => request?.id === id ? request.state : 3;
}
