import Harness

open Review

-- Check this test against the unchanged fixture.
example : walk (6, 0) = ([6, 5, 4, 3], some 2) := by rfl
example : walk (0, 0) = ([], none) := by rfl
example : walk (1, 0) = ([1], none) := by rfl
example : walk (3, 2) = ([3, 2, 1], none) := by rfl
