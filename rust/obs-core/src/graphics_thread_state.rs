//! Safe core of `libobs/obs-graphics-thread-state.c.h` (#7715): whether the
//! core's graphics thread runs.
//!
//! `obs_init_video()` and `stop_video()` ([`crate::video_init`]) change it;
//! the task queue ([`crate::task_queue`]) and the shutdown ask it from any
//! thread. It replaces the `thread_initialized` flag of `obs_core_video`,
//! which a video reset wrote under the graphics task mutex while
//! `obs_wait_for_destroy_queue()` read it without.

use std::sync::atomic::{AtomicU8, Ordering};

/// Where the graphics thread is in its life.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u8)]
pub enum Phase {
    /// No thread.
    Down,
    /// A video reset is creating the thread.
    Starting,
    /// The thread runs graphics tasks.
    Running,
    /// A video reset or the shutdown is joining the thread.
    Stopping,
}

/// The state of the one graphics thread. Each change is one atomic step; it
/// is false, and changes nothing, when the state is not the one before it.
#[derive(Debug)]
#[repr(transparent)]
pub struct GraphicsThreadState(AtomicU8);

impl Default for GraphicsThreadState {
    fn default() -> Self {
        Self::new()
    }
}

impl GraphicsThreadState {
    #[must_use]
    pub const fn new() -> Self {
        Self(AtomicU8::new(Phase::Down as u8))
    }

    fn step(&self, from: Phase, to: Phase) -> bool {
        self.0
            .compare_exchange(from as u8, to as u8, Ordering::SeqCst, Ordering::SeqCst)
            .is_ok()
    }

    /// Down to starting: the caller creates the thread.
    #[must_use]
    pub fn starting(&self) -> bool {
        self.step(Phase::Down, Phase::Starting)
    }

    /// Starting to running: the thread was created.
    pub fn started(&self) -> bool {
        self.step(Phase::Starting, Phase::Running)
    }

    /// Starting to down: the thread could not be created.
    pub fn start_failed(&self) -> bool {
        self.step(Phase::Starting, Phase::Down)
    }

    /// Running to stopping: the caller, and no other, joins the thread.
    #[must_use]
    pub fn stopping(&self) -> bool {
        self.step(Phase::Running, Phase::Stopping)
    }

    /// Stopping to down: the thread was joined.
    pub fn stopped(&self) -> bool {
        self.step(Phase::Stopping, Phase::Down)
    }

    /// Whether the thread exists, from [`started`](Self::started) to
    /// [`stopped`](Self::stopped), as the C flag was set.
    #[must_use]
    pub fn exists(&self) -> bool {
        let phase = self.0.load(Ordering::SeqCst);
        phase == Phase::Running as u8 || phase == Phase::Stopping as u8
    }
}
