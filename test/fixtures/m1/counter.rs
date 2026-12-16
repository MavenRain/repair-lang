//! An input program for the LLBC proofs. Extract with overflow checks on.

pub fn step(n: u32) -> u32 {
    n + 1
}

pub fn bounded(n: u32, limit: u32) -> u32 {
    if n <= limit {
        step(n)
    } else {
        limit
    }
}

pub fn shared(n: u32) -> u32 {
    let view = &n;
    *view
}

pub fn update(mut n: u32) -> u32 {
    let slot = &mut n;
    *slot += 1;
    n
}

pub fn countdown(n: u32) -> u32 {
    if n == 0 {
        n
    } else {
        countdown(n - 1)
    }
}

pub fn same_flag(left: bool, right: bool) -> bool {
    left == right
}

pub fn relay(left: bool, right: bool) -> bool {
    same_flag(left, right)
}
