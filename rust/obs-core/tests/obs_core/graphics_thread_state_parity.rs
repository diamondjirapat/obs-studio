//! Tier 3 for `libobs/obs-graphics-thread-state.c.h` (#7715): the original
//! (`oracle_obs_graphics_thread_state_*`) and the Rust entries take the same
//! steps, in any order, and give the same answers; after each step both say
//! the same about whether the thread exists. Differences: none (`create()`
//! returns NULL in neither: `bzalloc()` aborts when it has no memory).
use obs_core::ffi::graphics_thread_state::{
    obs_graphics_thread_state_create, obs_graphics_thread_state_destroy,
    obs_graphics_thread_state_exists, obs_graphics_thread_state_start_failed,
    obs_graphics_thread_state_started, obs_graphics_thread_state_starting,
    obs_graphics_thread_state_stopped, obs_graphics_thread_state_stopping,
};
use proptest::prelude::*;

/// `struct graphics_thread_state` of the original, opaque.
#[repr(C)]
struct Original {
    _private: [u8; 0],
}

unsafe extern "C" {
    fn oracle_obs_graphics_thread_state_create() -> *mut Original;
    fn oracle_obs_graphics_thread_state_destroy(state: *mut Original);
    fn oracle_obs_graphics_thread_state_starting(state: *mut Original) -> bool;
    fn oracle_obs_graphics_thread_state_started(state: *mut Original) -> bool;
    fn oracle_obs_graphics_thread_state_start_failed(state: *mut Original) -> bool;
    fn oracle_obs_graphics_thread_state_stopping(state: *mut Original) -> bool;
    fn oracle_obs_graphics_thread_state_stopped(state: *mut Original) -> bool;
    fn oracle_obs_graphics_thread_state_exists(state: *mut Original) -> bool;
}

/// (step taken, thread exists) after each step: 0 starting, 1 started,
/// 2 start_failed, 3 stopping, 4 stopped.
fn original(steps: &[u8], null: bool) -> Vec<(bool, bool)> {
    // SAFETY: one state (or NULL, which every entry accepts), destroyed last.
    unsafe {
        let state = if null {
            core::ptr::null_mut()
        } else {
            oracle_obs_graphics_thread_state_create()
        };
        let answers = steps
            .iter()
            .map(|step| {
                let taken = match step {
                    0 => oracle_obs_graphics_thread_state_starting(state),
                    1 => oracle_obs_graphics_thread_state_started(state),
                    2 => oracle_obs_graphics_thread_state_start_failed(state),
                    3 => oracle_obs_graphics_thread_state_stopping(state),
                    _ => oracle_obs_graphics_thread_state_stopped(state),
                };
                (taken, oracle_obs_graphics_thread_state_exists(state))
            })
            .collect();
        oracle_obs_graphics_thread_state_destroy(state);
        answers
    }
}

fn ported(steps: &[u8], null: bool) -> Vec<(bool, bool)> {
    // SAFETY: as in `original`.
    unsafe {
        let state = if null {
            core::ptr::null_mut()
        } else {
            obs_graphics_thread_state_create()
        };
        let answers = steps
            .iter()
            .map(|step| {
                let taken = match step {
                    0 => obs_graphics_thread_state_starting(state),
                    1 => obs_graphics_thread_state_started(state),
                    2 => obs_graphics_thread_state_start_failed(state),
                    3 => obs_graphics_thread_state_stopping(state),
                    _ => obs_graphics_thread_state_stopped(state),
                };
                (taken, obs_graphics_thread_state_exists(state))
            })
            .collect();
        obs_graphics_thread_state_destroy(state);
        answers
    }
}

/// A start, a stop and a failed start: every step is taken.
#[test]
fn a_whole_life_matches_c() {
    let life = [0, 1, 3, 4, 0, 2, 0, 1];
    let c = original(&life, false);
    assert!(c.iter().all(|(taken, _)| *taken), "{c:?}");
    assert_eq!(c, ported(&life, false));
    assert_eq!(original(&life, true), ported(&life, true));
}

proptest! {
    #![proptest_config(ProptestConfig::with_cases(obs_c_oracle::parity::cases(256)))]

    #[test]
    fn random_steps_match_c(steps in prop::collection::vec(0u8..5, 0..40)) {
        prop_assert_eq!(original(&steps, false), ported(&steps, false));
    }
}
