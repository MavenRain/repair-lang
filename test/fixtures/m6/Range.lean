import Init

-- This helper has the same shape but is outside the route.
def spare (n limit : UInt32) : Bool := if n > limit then true else false

def initial (n limit : UInt32) : Bool :=
  if n > limit then true else false

-- Preserve this space between the two edits.
def further (n limit : UInt32) : Bool :=
  if n >= limit then true else false

def route (n limit : UInt32) : UInt32 :=
  let take : UInt32 := if n != 0 && initial n limit then 1 else 0
  if n > 1 && further n limit then take + 2 else take
