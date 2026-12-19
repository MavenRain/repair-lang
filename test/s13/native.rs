//! Independent test of the extracted async declaration. The caller
//! writes walk.rs from the applied checkout. All futures must complete
//! in one poll. No I/O, timer or executor is used.

use std::cell::RefCell;
use std::future::Future;
use std::pin::pin;
use std::task::{Context, Poll, Waker};
use std::time::Duration;

/// The database interface has no calls on this path.
trait TNDatabase {}
impl TNDatabase for () {}

/// An opaque value threaded through requests.
#[derive(Clone, Copy)]
struct ConsensusHeaderDigest;
/// Unused bus handle.
struct ConsensusBusApp;
/// Unused chain handle.
struct ConsensusChain;

/// In-memory record of calls from the included declaration.
struct PrimaryNetworkHandle {
    /// Request heights in call order.
    calls: RefCell<Vec<u64>>,
    /// Simulate one transient error on the first call.
    retry_first: bool,
    /// Simulate an unreadable epoch.
    abort: bool,
}

/// Responses offered by the controlled peer.
enum ConsensusHeaderResult {
    /// The next requested height and hash.
    Continue(u64, ConsensusHeaderDigest),
    /// End the walk.
    Done,
    /// Repeat this call.
    Retry,
    /// Give up in the named epoch.
    Abort(u64),
}

macro_rules! info {
    ($($tokens:tt)*) => {};
}

macro_rules! warn {
    (target: $target:literal, $epoch:ident, $($tokens:tt)*) => {
        let _ = $epoch;
    };
}

/// Keep retry control flow without wall time.
mod tokio {
    /// Timer interface used by the extracted function.
    pub(super) mod time {
        /// Always ready.
        pub(crate) async fn sleep(_: std::time::Duration) {}
    }
}

/// End after a zero request so that a failing test is finite.
/// Test inputs reach the floor in at most six steps.
async fn get_consensus_output<DB: TNDatabase>(
    number: u64,
    hash: ConsensusHeaderDigest,
    _: &DB,
    _: &ConsensusBusApp,
    peer: &PrimaryNetworkHandle,
    _: &ConsensusChain,
    _: u64,
) -> ConsensusHeaderResult {
    peer.calls
        .try_borrow_mut()
        .map_or(ConsensusHeaderResult::Abort(0), |mut calls| {
            calls.push(number);
            match () {
                () if peer.abort || calls.len() > 8 => ConsensusHeaderResult::Abort(0),
                () if calls.len() == 1 && peer.retry_first => ConsensusHeaderResult::Retry,
                () if number == 0 => ConsensusHeaderResult::Done,
                () => ConsensusHeaderResult::Continue(number.saturating_sub(1), hash),
            }
        })
}

include!("walk.rs");

/// Only a ready future yields an observation.
fn requests(start: u64, floor: u64, retry_first: bool, abort: bool) -> Option<Vec<u64>> {
    let peer = PrimaryNetworkHandle {
        calls: RefCell::default(),
        retry_first,
        abort,
    };
    let ready = {
        let mut future = pin!(get_consensus_header_range(
            start,
            ConsensusHeaderDigest,
            &(),
            &ConsensusBusApp,
            &peer,
            &ConsensusChain,
            floor,
        ));
        future
            .as_mut()
            .poll(&mut Context::from_waker(Waker::noop()))
    };
    match ready {
        Poll::Ready(()) => Some(peer.calls.into_inner()),
        Poll::Pending => None,
    }
}

/// Observe the complete request sequence.
#[test]
fn first_stored_output_ends_walk() {
    assert_eq!(requests(6, 0, false, false), Some(vec![6, 5, 4, 3, 2, 1]));
}

/// Positive endpoints must still be fetched.
#[test]
fn inclusive_interval() {
    assert_eq!(requests(9, 6, false, false), Some(vec![9, 8, 7, 6]));
}

/// Both a singleton and an empty interval at high values.
#[test]
fn last_height() {
    assert_eq!(
        requests(u64::MAX, u64::MAX, false, false),
        Some(vec![u64::MAX])
    );
    assert_eq!(requests(10, 11, false, false), Some(vec![]));
}

/// The second visit still honors the lower endpoint.
#[test]
fn retry_and_abort() {
    assert_eq!(requests(8, 7, true, false), Some(vec![8, 8, 7]));
    assert_eq!(requests(8, 7, false, true), Some(vec![8]));
}
