addToLibrary({
  $LudorkTaskStacks__deps: ['$stackSave', '$stackRestore', 'emscripten_stack_get_base',
    'emscripten_stack_get_end', 'emscripten_stack_set_limits', '__cxa_get_globals'],
  $LudorkTaskStacks: {
    tasks: new Map(),

    save() {
      // libc++abi's caught-exception stack and uncaught count are per thread.
      // A task may yield from a catch handler or from an unwinding destructor.
      const eh = ___cxa_get_globals();
      return {
        eh,
        sp: stackSave(),
        base: _emscripten_stack_get_base(),
        end: _emscripten_stack_get_end(),
        caught: {{{ makeGetValue('eh', 0, '*') }}},
        uncaught: {{{ makeGetValue('eh', POINTER_SIZE, 'i32') }}}
      };
    },

    restore(stack) {
      const eh = stack.eh;
      {{{ makeSetValue('eh', 0, 'stack.caught', '*') }}};
      {{{ makeSetValue('eh', POINTER_SIZE, 'stack.uncaught', 'i32') }}};
      _emscripten_stack_set_limits(stack.base, stack.end);
#if STACK_OVERFLOW_CHECK >= 2
      // A terminating task still unwinds through its caller. The public
      // assertion wrapper refuses calls once exit handlers have finished.
      wasmExports['__set_stack_limits'](stack.base, stack.end);
#endif
      stackRestore(stack.sp);
    }
  },

  ludorkResumeBackgroundTask__deps: ['$LudorkTaskStacks', 'ludorkBackgroundTaskEntry', '$stringToNewUTF8', '$ExitStatus'],
  ludorkResumeBackgroundTask__async: true,
  ludorkResumeBackgroundTask: async (work, failure, bottom, top, errorOut) => {
    const stacks = LudorkTaskStacks;
    const caller = stacks.save();
    try {
      return await new Promise((resolve, reject) => {
        let task = stacks.tasks.get(work);
        if (task) {
          const resume = task.resume;
          task.resume = null;
          task.resolve = resolve;
          task.reject = reject;
          resume();
          return;
        }

        task = { resume: null, resolve, reject };
        stacks.tasks.set(work, task);
        stacks.restore({ eh: caller.eh, sp: top, base: top, end: bottom, caught: 0, uncaught: 0 });
#if STACK_OVERFLOW_CHECK
        writeStackCookie();
#endif
        // Resolve the latest caller only after the export has returned. Its
        // stack and work address can then be reused by the next task.
        _ludorkBackgroundTaskEntry(work, failure).then(
          () => { stacks.tasks.delete(work); task.resolve(1); },
          error => { stacks.tasks.delete(work); task.reject(error); }
        );
      });
    } catch (error) {
      stacks.tasks.delete(work);
      if (ABORT || error instanceof ExitStatus || error === 'unwind' || error instanceof WebAssembly.RuntimeError) {
        throw error;
      }
      const message = stringToNewUTF8(String(error));
      {{{ makeSetValue('errorOut', 0, 'message', '*') }}};
      return 1;
    } finally {
      stacks.restore(caller);
    }
  },

  ludorkYieldBackgroundTask__deps: ['$LudorkTaskStacks'],
  ludorkYieldBackgroundTask__async: true,
  ludorkYieldBackgroundTask: async work => {
    const stacks = LudorkTaskStacks;
    const saved = stacks.save();
    const task = stacks.tasks.get(work);
    await new Promise(resume => {
      task.resume = resume;
      const caller = task.resolve;
      task.resolve = null;
      task.reject = null;
      caller(0);
    });
    stacks.restore(saved);
  }
});
