// Run in a fresh directory with the two-file patch already applied.
include!("range.rs");

fn count(n: u32, limit: u32) -> u64 {
    (u64::from(n) + 1).saturating_sub(u64::from(limit.max(1)))
}

fn compare_length(n: u32, limit: u32) {
    let expected = match count(n, limit) {
        0 => 0,
        1 => 1,
        _ => 3,
    };
    assert_eq!(route(n, limit), expected, "n={n} limit={limit}");
}

#[test]
fn every_byte_pair() {
    (0..=255).for_each(|n| (0..=255).for_each(|limit| compare_length(n, limit)));
}

#[test]
fn sides_of_word_boundaries() {
    let edges = [
        0, 1, 2, 255, 256, 65535, 65536,
        0x7fff_ffff, 0x8000_0000, u32::MAX - 1, u32::MAX,
    ];
    edges.into_iter().for_each(|n| {
        edges.into_iter().for_each(|limit| compare_length(n, limit))
    });
}

// Read enough values to distinguish four completed visits from a pending fifth.
fn compare_prefix(n: u32, limit: u32) {
    let first = route(n, limit);
    assert!(first <= 3, "n={n} limit={limit} bits={first}");
    let start = (first & 1 != 0).then_some(n);
    let visits = std::iter::successors(start, |&height| {
        assert!(height > 0, "n={n} limit={limit} height=0");
        let bits = route(height, limit);
        assert!(bits <= 3, "n={n} limit={limit} height={height} bits={bits}");
        (bits & 2 != 0).then(|| {
            assert!(height > 1, "n={n} limit={limit} height={height} underflow");
            height - 1
        })
    });
    let required = (limit.max(1)..=n).rev();
    assert!(visits.take(5).eq(required.take(5)), "n={n} limit={limit}");
}

#[test]
fn four_visits_and_the_continuation() {
    (0..=255).for_each(|n| (0..=255).for_each(|limit| compare_prefix(n, limit)));
    [1, 2, 4, 5, 6, 7, 32, 1024, 0x8000_0000, u32::MAX]
        .into_iter()
        .for_each(|n| {
            (0..=6).for_each(|gap| compare_prefix(n, n.saturating_sub(gap)));
            compare_prefix(n, 0);
        });
}
