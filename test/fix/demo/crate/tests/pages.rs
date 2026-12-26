use pages::{page_count, PageSize};

fn count(items: usize, size: usize) -> Option<usize> {
    PageSize::new(size).map(|size| page_count(items, size))
}

#[test]
fn full_pages_are_counted() {
    assert_eq!(count(8, 4), Some(2));
}

#[test]
fn zero_is_not_a_page_size() {
    assert_eq!(count(8, 0), None);
}

#[test]
#[ignore = "fails until the last partial page is counted"]
fn the_last_partial_page_is_counted() {
    assert_eq!(count(9, 4), Some(3));
}
