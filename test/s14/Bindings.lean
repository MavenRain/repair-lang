import Init.System.IO

-- Run the same command as the live driver. Use a fresh environment per case.
structure Locator where
  lean : String
  root : String
  adapter : String
  dir : System.FilePath

inductive Expected where
  | located (sites : String)
  | refused

def checkCase (test : Locator) (name src graph : String) (expect : Expected) : IO Unit := do
  let dir := test.dir / name
  IO.FS.createDir dir
  let file := dir / "Range.lean"
  let refs := dir / "graph.tsv"
  IO.FS.writeFile file src
  IO.FS.writeFile refs graph
  let result <- IO.Process.output {
    cmd := test.lean
    args := #["-j1", "-M", "2048", "-t", "0", "-DwarningAsError=true",
      "--run", test.adapter, test.root, file.toString, refs.toString]
    env := #[("LEAN_PATH", some (dir.toString ++ "/bogus-lean-path"))] }
  let (code, answer) : Prod UInt32 String := match expect with
    | .located sites => (0, sites)
    | .refused => (7, "")
  IO.println s!"{name} exit {result.exitCode}"
  unless result.exitCode == code && result.stdout == answer && result.stderr.isEmpty do
    throw (IO.userError s!"unexpected locator result for {name}: {result.stderr}")

def main (args : List String) : IO UInt32 := do
  let [lean, root, adapter, path] := args | return 2
  let dir := System.FilePath.mk path
  let test : Locator := { lean, root, adapter, dir }
  let source <- IO.FS.readFile (dir / "Range.lean")
  let graph <- IO.FS.readFile (dir / "graph.tsv")
  let expected <- IO.FS.readFile "test/s14/sites.tsv"
  checkCase test "original" source graph (.located expected)
  let refused := fun name src refs => checkCase test name src refs .refused
  refused "unrelated" source (graph.replace "further,initial" "initial,spare")
  refused "incomplete" source (graph.replace "further,initial" "initial")
  refused "module" source (graph.replace "Range" "Other")
  refused "import" (source.replace "import Init" "import Lean") graph
  refused "domain" (source.replace "UInt32" "UInt64") graph
  refused "operands" (source.replace "n >= limit" "limit >= n") graph
  refused "noncomparison" (source.replace "n >= limit" "n = limit") graph
  refused "body" (source.replace "n >= limit" "n + 1 >= limit") graph
  refused "disconnected" (source.replace "initial n limit" "spare n limit") graph
  refused "warning" (source ++ "\nset_option warningAsError false\n#check initial\n") graph
  refused "instance" (source.replace "def further" "local instance (priority := high) : LE UInt32 := { le := fun a b => a.toNat < b.toNat }\nlocal instance (priority := high) (a b : UInt32) : Decidable (a >= b) := inferInstanceAs (Decidable (b.toNat < a.toNat))\ndef further") graph
  refused "nonascii" (source ++ "-- \u00e9\n") graph
  return 0
