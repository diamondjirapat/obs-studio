//! `obs_graphics_thread_state_*` (#7715): the hidden entries of
//! `libobs/obs-graphics-thread-state.c.h`. The state is
//! [`crate::graphics_thread_state::GraphicsThreadState`], owned by a `Box`
//! behind the core's opaque `struct graphics_thread_state *`.
//!
//! NULL has no thread and every change of it is false, as in the C. `create()`
//! is never NULL.
use crate::graphics_thread_state::GraphicsThreadState;

/// `obs_graphics_thread_state_create()`: no thread. Never NULL.
#[unsafe(no_mangle)]
pub extern "C" fn obs_graphics_thread_state_create() -> *mut GraphicsThreadState {
    Box::into_raw(Box::new(GraphicsThreadState::new()))
}

/// `obs_graphics_thread_state_destroy()`. NULL does nothing.
///
/// # Safety
/// `state` is NULL or comes from [`obs_graphics_thread_state_create`], is not
/// destroyed, and no other call on it runs or follows.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_graphics_thread_state_destroy(state: *mut GraphicsThreadState) {
    if !state.is_null() {
        // SAFETY: the caller's contract: the `Box` of `create()`, last use.
        drop(unsafe { Box::from_raw(state) });
    }
}

/// `obs_graphics_thread_state_starting()`: down to starting. False for NULL.
///
/// # Safety
/// `state` is NULL or comes from [`obs_graphics_thread_state_create`] and is
/// not destroyed.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_graphics_thread_state_starting(
    state: *const GraphicsThreadState,
) -> bool {
    // SAFETY: the caller's contract.
    unsafe { state.as_ref() }.is_some_and(GraphicsThreadState::starting)
}

/// `obs_graphics_thread_state_started()`: starting to running. False for NULL.
///
/// # Safety
/// `state` is NULL or comes from [`obs_graphics_thread_state_create`] and is
/// not destroyed.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_graphics_thread_state_started(
    state: *const GraphicsThreadState,
) -> bool {
    // SAFETY: the caller's contract.
    unsafe { state.as_ref() }.is_some_and(GraphicsThreadState::started)
}

/// `obs_graphics_thread_state_start_failed()`: starting to down. False for NULL.
///
/// # Safety
/// `state` is NULL or comes from [`obs_graphics_thread_state_create`] and is
/// not destroyed.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_graphics_thread_state_start_failed(
    state: *const GraphicsThreadState,
) -> bool {
    // SAFETY: the caller's contract.
    unsafe { state.as_ref() }.is_some_and(GraphicsThreadState::start_failed)
}

/// `obs_graphics_thread_state_stopping()`: running to stopping. False for NULL.
///
/// # Safety
/// `state` is NULL or comes from [`obs_graphics_thread_state_create`] and is
/// not destroyed.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_graphics_thread_state_stopping(
    state: *const GraphicsThreadState,
) -> bool {
    // SAFETY: the caller's contract.
    unsafe { state.as_ref() }.is_some_and(GraphicsThreadState::stopping)
}

/// `obs_graphics_thread_state_stopped()`: stopping to down. False for NULL.
///
/// # Safety
/// `state` is NULL or comes from [`obs_graphics_thread_state_create`] and is
/// not destroyed.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_graphics_thread_state_stopped(
    state: *const GraphicsThreadState,
) -> bool {
    // SAFETY: the caller's contract.
    unsafe { state.as_ref() }.is_some_and(GraphicsThreadState::stopped)
}

/// `obs_graphics_thread_state_exists()`: whether the thread exists. False for NULL.
///
/// # Safety
/// `state` is NULL or comes from [`obs_graphics_thread_state_create`] and is
/// not destroyed.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn obs_graphics_thread_state_exists(
    state: *const GraphicsThreadState,
) -> bool {
    // SAFETY: the caller's contract.
    unsafe { state.as_ref() }.is_some_and(GraphicsThreadState::exists)
}
