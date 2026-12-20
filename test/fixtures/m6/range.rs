// This helper has the same shape but is outside the route.
pub fn spare(n: u32, limit: u32) -> bool { n > limit }

fn initial(n: u32, limit: u32) -> bool {
    n > limit
}

// Preserve this space between the two edits.
fn further(n: u32, limit: u32) -> bool {
    n >= limit
}

pub fn route(n: u32, limit: u32) -> u32 {
    let take = if n != 0 && initial(n, limit) { 1 } else { 0 };
    if n > 1 && further(n, limit) { take + 2 } else { take }
}
