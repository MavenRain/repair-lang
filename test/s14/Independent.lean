-- Append to the source under test. No harness or search code is imported.
namespace Independent

def count (n limit : UInt32) : Nat :=
  (n.toNat + 1) - max 1 limit.toNat

def flags (length : Nat) : UInt32 :=
  if length = 0 then 0 else if length = 1 then 1 else 3

-- A diagnostic independent of the proof tactics.
example : route 65536 65536 = flags (count 65536 65536) := by decide +kernel

theorem byCount (n limit : UInt32) :
    route n limit = flags (count n limit) := by
  simp [route, initial, further, flags, count]
  simp only [UInt32.lt_iff_toNat_lt, UInt32.le_iff_toNat_le,
    <- UInt32.toNat_inj (a := n) (b := 0), UInt32.toNat_zero, UInt32.toNat_one]
  by_cases empty : n.toNat + 1 - max 1 limit.toNat = 0
  all_goals by_cases last : n.toNat + 1 - max 1 limit.toNat = 1
  all_goals simp only [*, if_true, if_false]
  all_goals repeat' split
  all_goals first | rfl | omega

#print axioms byCount

end Independent
