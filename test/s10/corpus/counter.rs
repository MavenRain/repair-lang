pub fn deliver(events: u32, window: u32) -> u32 {
    if events <= window { write_receipt(events) } else { window }
}

pub fn write_receipt(events: u32) -> u32 {
    events + 1
}

pub fn extend(credit: u32, ceiling: u32) -> u32 {
    if credit == ceiling { ceiling } else { credit + 1 }
}

pub fn dispatch(queued: u32, workers: u32) -> u32 {
    if queued > workers { workers } else { queued }
}
