pub fn admit(waiting: u32, active: u32, limit: u32) -> bool {
    waiting < limit && active < limit
}

pub fn remaining(depth: u32, size: u32) -> u32 {
    if depth < size { size - depth } else { 0 }
}

pub fn drained(messages: u32) -> bool {
    messages == 0
}
