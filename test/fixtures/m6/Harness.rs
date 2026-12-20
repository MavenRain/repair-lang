include!("counter.rs");

use std::fmt::Write;

#[derive(Debug, PartialEq)]
struct Window {
    visited: Vec<u32>,
    next: Option<u32>,
}

fn checked_route(n: u32, limit: u32) -> Result<u32, &'static str> {
    let word = route(n, limit);
    if word > 3 || (n == 0 && word != 0) || (n == 1 && word >= 2) {
        Err("bad direction")
    } else {
        Ok(word)
    }
}

fn walk(n: u32, limit: u32) -> Result<Window, &'static str> {
    let start = (checked_route(n, limit)? & 1 == 1).then_some(n);
    (0..4).try_fold(Window { visited: Vec::new(), next: start }, |mut w, _| {
        if let Some(height) = w.next {
            w.visited.push(height);
            w.next = match checked_route(height, limit)? {
                0 | 1 => None,
                2 | 3 => Some(height.checked_sub(1).ok_or("underflow")?),
                _ => Err("bad direction")?,
            };
        }
        Ok(w)
    })
}

#[test]
fn four_visits_leave_the_next_height() {
    assert_eq!(walk(0, 0), Ok(Window { visited: Vec::new(), next: None }));
    assert_eq!(
        walk(6, 0),
        Ok(Window { visited: vec![6, 5, 4, 3], next: Some(2) })
    );
}

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let mut out = String::new();
    let mut traces = String::from("--\n");
    include_str!("calls").lines().enumerate().try_for_each(
        |(i, query)| -> Result<(), Box<dyn std::error::Error>> {
            let (x, y) = query.split_once(',').ok_or("bad call")?;
            let n = x.parse::<u32>()?;
            let limit = y.parse::<u32>()?;
            let word = checked_route(n, limit)?;
            writeln!(out, "{query}\t{word}")?;
            if i < 8 {
                let window = walk(n, limit)?;
                let heights = if window.visited.is_empty() {
                    "-".to_string()
                } else {
                    window.visited.iter().map(u32::to_string).collect::<Vec<_>>().join(",")
                };
                let next = window.next.map_or_else(|| "-".to_string(), |x| x.to_string());
                writeln!(traces, "{query}\t{heights}\t{next}")?;
            }
            Ok(())
        },
    )?;
    print!("{out}{traces}");
    Ok(())
}
