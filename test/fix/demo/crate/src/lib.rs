//! Pages of a list.

use std::num::NonZeroUsize;

/// The number of items on one full page. It is never zero.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct PageSize(NonZeroUsize);

impl PageSize {
    /// A page size, or nothing for zero.
    pub fn new(size: usize) -> Option<Self> {
        NonZeroUsize::new(size).map(Self)
    }
}

/// The number of pages that hold `items` items.
pub fn page_count(items: usize, size: PageSize) -> usize {
    items / size.0
}
