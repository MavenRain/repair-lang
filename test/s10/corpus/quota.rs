pub fn allow(used: u32, cap: u32, pending: u32, burst: u32) -> bool {
    used < cap && pending <= burst
}

pub fn renew(elapsed: u32, expiry: u32) -> bool {
    elapsed > expiry
}

pub fn reserve(pages: u32, allowance: u32) -> bool {
    pages < allowance
}
