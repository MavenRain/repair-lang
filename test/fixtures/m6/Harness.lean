import Range

namespace Review

abbrev Point := Prod UInt32 UInt32
abbrev Window := Prod (List UInt32) (Option UInt32)
abbrev Readings := Prod (List UInt32) (List Window)

def calls : List Point :=
  [(0, 0), (1, 0), (1, 1), (1, 2), (2, 2), (3, 2), (6, 0),
   (4294967295, 4294967295), (5, 0), (4, 0), (3, 0),
   (4294967294, 4294967295), (4294967293, 4294967295),
   (4294967292, 4294967295), (2, 3)]

def required : Readings :=
  ([0, 1, 1, 0, 1, 3, 3, 1, 3, 3, 3, 0, 0, 0, 0],
   [([], none), ([1], none), ([1], none), ([], none),
    ([2], none), ([3, 2], none), ([6, 5, 4, 3], some 2),
    ([4294967295], none)])

def visit (limit : UInt32) : Nat -> UInt32 -> Window
  | 0, n => ([], some n)
  | fuel + 1, n =>
    if route n limit >= 2 then
      let (xs, next) := visit limit fuel (n - 1)
      (n :: xs, next)
    else ([n], none)

def walk (p : Point) : Window :=
  let bits := route p.1 p.2
  if bits == 1 || bits == 3 then visit p.2 4 p.1 else ([], none)

def readings : Readings :=
  (calls.map (fun p => route p.1 p.2), (calls.take 8).map walk)

def query (p : Point) : String := s!"{p.1},{p.2}"

def traceAt (p : Point) : String :=
  let (xs, next) := walk p
  let heights := if xs.isEmpty then "-" else String.intercalate "," (xs.map toString)
  let resume := (next.map toString).getD "-"
  s!"{query p}\t{heights}\t{resume}\n"

def report : String :=
  String.join (calls.map (fun p => s!"{query p}\t{route p.1 p.2}\n")) ++
  "--\n" ++ String.join ((calls.take 8).map traceAt)

#eval IO.print report

end Review
