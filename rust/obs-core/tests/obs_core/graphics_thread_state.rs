//! Tier 1: the state of the core's graphics thread (#7715).

use std::sync::atomic::{AtomicUsize, Ordering};

use obs_core::ffi::graphics_thread_state::{
    obs_graphics_thread_state_create, obs_graphics_thread_state_destroy,
    obs_graphics_thread_state_exists, obs_graphics_thread_state_start_failed,
    obs_graphics_thread_state_started, obs_graphics_thread_state_starting,
    obs_graphics_thread_state_stopped, obs_graphics_thread_state_stopping,
};
use obs_core::graphics_thread_state::GraphicsThreadState;

#[test]
fn the_thread_exists_from_started_to_stopped() {
    let state = GraphicsThreadState::new();
    assert!(!state.exists());
    assert!(state.starting());
    assert!(!state.exists(), "not created yet");
    assert!(state.started());
    assert!(state.exists());
    assert!(state.stopping());
    assert!(state.exists(), "not joined yet");
    assert!(state.stopped());
    assert!(!state.exists());
    assert!(state.starting(), "a reset starts the next one");
}

#[test]
fn a_failed_start_goes_back_to_no_thread() {
    let state = GraphicsThreadState::new();
    assert!(state.starting());
    assert!(state.start_failed());
    assert!(!state.exists());
    assert!(!state.stopping(), "nothing to join");
    assert!(state.starting());
}

/// Two stops at once must not both join the thread.
#[test]
fn only_one_caller_joins() {
    for _ in 0..200 {
        let state = GraphicsThreadState::new();
        assert!(state.starting() && state.started());
        let joins = AtomicUsize::new(0);
        std::thread::scope(|scope| {
            for _ in 0..2 {
                scope.spawn(|| {
                    if state.stopping() {
                        joins.fetch_add(1, Ordering::SeqCst);
                    }
                });
            }
        });
        assert_eq!(joins.load(Ordering::SeqCst), 1);
    }
}

#[test]
fn null_has_no_thread() {
    let null = core::ptr::null_mut();
    // SAFETY: every entry accepts NULL.
    unsafe {
        assert!(!obs_graphics_thread_state_exists(null));
        assert!(!obs_graphics_thread_state_starting(null));
        assert!(!obs_graphics_thread_state_started(null));
        assert!(!obs_graphics_thread_state_start_failed(null));
        assert!(!obs_graphics_thread_state_stopping(null));
        assert!(!obs_graphics_thread_state_stopped(null));
        obs_graphics_thread_state_destroy(null);
    }
    let state = obs_graphics_thread_state_create();
    assert!(!state.is_null());
    // SAFETY: made above, destroyed once.
    unsafe { obs_graphics_thread_state_destroy(state) };
}
