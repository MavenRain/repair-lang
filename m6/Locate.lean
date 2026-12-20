import Lean

open Lean

namespace Locate

-- This is the internal closure of one legacy Range module. Resolve
-- both names from the compiled root. Require independent leaf bodies.
structure Dependencies where
  left : Name
  right : Name
  deriving BEq, Repr, DecidableEq

-- The compact graph wire is ASCII in this fragment.
abbrev Field := List UInt8
def field (s : String) : Field := s.toByteArray.data.toList
def letter (x : UInt8) : Bool := (65 <= x && x <= 90) || (97 <= x && x <= 122)
def simple (s : Field) : Name :=
  Name.mkSimple (String.ofList (s.map (fun x => Char.ofNat x.toNat)))

def symbol (line : Field) : Option (Prod Field Field) :=
  match line.splitOn 9 with
  | [s, moduleName, visibility, kind, name, refs] => do
    guard (s == field "S" && moduleName == field "Range")
    guard (visibility == field "exported" && kind == field "definition")
    guard (!name.isEmpty && name.all letter)
    return (name, refs)
  | _ => none

def dependencies (tsv : String) : Option Dependencies := do
  let h :: rows := (field tsv).splitOn 10 | none
  guard (h == field "M\tRange" && rows.getLast? == some [])
  let defs <- rows.dropLast.mapM symbol
  let names := defs.map Prod.fst
  guard (names.Pairwise (fun a b => a < b))
  let some refs := defs.lookup (field "route") | none
  let [a, b] := refs.splitOn 44 | none
  guard (a < b)
  guard (defs.lookup a == some [] && defs.lookup b == some [])
  return { left := simple a, right := simple b }

def fixture (refs : String) : String :=
  "M\tRange\nS\tRange\texported\tdefinition\ta\t\n" ++
  "S\tRange\texported\tdefinition\tb\t\n" ++
  "S\tRange\texported\tdefinition\troute\t" ++ refs ++ "\n"

example : (["a,b", "a", "a,a", "a,c", "a,b,b", "b,a"].map
    (fun refs => dependencies (fixture refs))) =
    [some { left := `a, right := `b }, none, none, none, none, none] := by decide +kernel

structure Span where
  start : Nat
  stop : Nat
  deriving BEq, DecidableEq

def Span.contains (outer inner : Span) : Bool :=
  outer.start <= inner.start && inner.start < inner.stop && inner.stop <= outer.stop

def declaration (file : FileMap) (r : DeclarationRange) : Span :=
  { start := (file.ofPosition r.pos).byteIdx
    stop := (file.ofPosition r.endPos).byteIdx }

def extent (s : Syntax) : Option Span := do
  let r <- s.getRange? (canonicalOnly := true)
  return { start := r.start.byteIdx, stop := r.stop.byteIdx }

structure Site where
  name : Name
  decl : Span
  selection : Span
  tree : Span
  token : Span
  op : String

def Site.valid (s : Site) : Bool :=
  s.decl.contains s.selection && s.decl.contains s.tree &&
  s.selection.stop <= s.tree.start && s.tree.contains s.token &&
  s.tree.start < s.token.start && s.token.stop < s.tree.stop &&
  s.token.stop - s.token.start == s.op.utf8ByteSize &&
  ["<", "<=", ">", ">=", "==", "!="].contains s.op

def sample : Site := {
  name := `guardName, decl := {start := 0, stop := 60}
  selection := {start := 4, stop := 13}, tree := {start := 30, stop := 39}
  token := {start := 32, stop := 33}, op := ">" }

example : ([sample, {sample with op := "+"},
    {sample with token := {start := 30, stop := 30}},
    {sample with token := {start := 39, stop := 40}},
    {sample with selection := sample.tree},
    {sample with decl := sample.selection}].map Site.valid) =
    [true, false, false, false, false, false] := by decide +kernel

structure Arguments where
  n : Span
  limit : Span
  ty : Span
  left : Span
  right : Span

def Arguments.bound (a : Arguments) (s : Site) : Bool :=
  s.decl.contains a.n && s.decl.contains a.limit && s.decl.contains a.ty &&
  s.selection.stop <= a.n.start && a.n.stop <= a.limit.start &&
  a.limit.stop <= a.ty.start && a.ty.stop <= s.tree.start &&
  s.tree.contains a.left && s.tree.contains a.right &&
  a.left.start == s.tree.start && a.left.stop <= s.token.start &&
  s.token.stop <= a.right.start && a.right.stop == s.tree.stop

def args : Arguments :=
  { n := { start := 15, stop := 16 }, limit := { start := 17, stop := 22 }
    ty := { start := 23, stop := 29 }, left := { start := 30, stop := 31 }
    right := { start := 34, stop := 39 } }

example : ([args, { args with right := args.left }, { args with n := args.ty },
    { args with limit := args.left }].map (fun a => a.bound sample)) =
    [true, false, false, false] := by decide +kernel

inductive Condition where
  | proposition
  | boolean
  deriving BEq, DecidableEq

def comparison : String -> Option (Prod Name Condition)
  | "<" => some (``LT.lt, .proposition)
  | "<=" => some (``LE.le, .proposition)
  | ">" => some (``GT.gt, .proposition)
  | ">=" => some (``GE.ge, .proposition)
  | "==" => some (``BEq.beq, .boolean)
  | "!=" => some (``bne, .boolean)
  | _ => none

example : (["<", "<=", ">", ">=", "==", "!=", "+"].map comparison) =
    [some (``LT.lt, .proposition), some (``LE.le, .proposition),
     some (``GT.gt, .proposition), some (``GE.ge, .proposition),
     some (``BEq.beq, .boolean), some (``bne, .boolean), none] := by decide +kernel

def surrounds (s : Site) (a : Arguments) (body : Span) : Bool :=
  s.decl.contains body && a.ty.stop <= body.start &&
  body.start < s.tree.start && s.tree.stop < body.stop

example : ([{start := 29, stop := 60}, sample.tree, sample.decl,
    {start := 29, stop := 61}, {start := 30, stop := 50}].map
    (surrounds sample args)) = [true, false, false, false, false] := by decide +kernel

structure Binding where
  site : Site
  arguments : Arguments
  body : Span
  condition : Condition

def Condition.label : Condition -> String
  | .proposition => "Prop"
  | .boolean => "Bool"

-- A Boolean comparison is coerced to a proposition by testing for true.
-- Inspect the kernel term as well as the token and its source operands.
def conditionTerm (kind : Condition) (test : Expr) : Option Expr := do
  match kind with
  | .proposition => return test
  | .boolean =>
    guard (test.isAppOf ``Eq)
    let [ty, cmp, rhs] := test.getAppArgs.toList | none
    guard (ty.isConstOf ``Bool && rhs.isConstOf ``Bool.true)
    return cmp.consumeMData

def checkBody (baseEnv : Environment) (body : Expr) (op : String) : Option Condition := do
  let (name, kind) <- comparison op
  let .lam _ _ tail _ := body.consumeMData | none
  let .lam _ _ value _ := tail.consumeMData | none
  let term := value.consumeMData
  guard (term.isAppOf ``ite)
  let [ty, test, decInst, yes, no] := term.getAppArgs.toList | none
  guard (ty.isConstOf ``Bool && yes.isConstOf ``Bool.true && no.isConstOf ``Bool.false)
  guard (decInst.getUsedConstants.all baseEnv.contains)
  let cmp <- conditionTerm kind test.consumeMData
  guard (cmp.isAppOf name)
  let [word, inst, x, y] := cmp.getAppArgs.toList | none
  guard (word.isConstOf ``UInt32)
  guard (inst.getUsedConstants.all baseEnv.contains)
  let .bvar 1 := x.consumeMData | none
  let .bvar 0 := y.consumeMData | none
  return kind

def definition? (env : Environment) (name result : Name) : Option Expr := do
  let some (.defnInfo info) := env.find? name | none
  let .safe := info.safety | none
  let .forallE _ a (.forallE _ b c .default) .default := info.type | none
  guard (a.isConstOf ``UInt32 && b.isConstOf ``UInt32 && c.isConstOf result)
  guard (!info.value.hasSorry)
  return info.value

def atName (file : FileMap) (baseEnv env : Environment) (cmds : Array Syntax)
    (name : Name) : Option Binding := do
  let value <- definition? env name ``Bool
  let r <- declRangeExt.find? (level := .server) env name
  let decl := declaration file r.range
  let selection := declaration file r.selectionRange
  let [cmd] := cmds.toList.filter (fun cmd => extent cmd == some decl) | none
  let `(command| def $id:ident ($n:ident $limit:ident : $ty:ident) : Bool := $rhs:term) := cmd | none
  let `(term| if $cond:term then true else false) := rhs | none
  let body <- extent rhs.raw
  guard (id.getId == name && extent id.raw == some selection)
  guard (n.getId == `n && limit.getId == `limit && ty.getId == `UInt32)
  let [x, op, y] := cond.raw.getArgs.toList | none
  guard (x.isIdent && x.getId == `n && op.isAtom && y.isIdent && y.getId == `limit)
  let tree <- extent cond.raw
  let token <- extent op
  let site : Site := { name, decl, selection, tree, token, op := op.getAtomVal }
  guard site.valid
  let arguments : Arguments := {
    n := <- extent n.raw, limit := <- extent limit.raw, ty := <- extent ty.raw
    left := <- extent x, right := <- extent y }
  guard (arguments.bound site && surrounds site arguments body)
  let condition <- checkBody baseEnv value site.op
  return { site, arguments, body, condition }

def spanText (r : Span) : String := s!"{r.start}\t{r.stop}"

def Binding.render (entry : Binding) : String :=
  let s := entry.site
  let a := entry.arguments
  s!"{s.name}\t{spanText s.decl}\t{spanText s.selection}\t" ++
  s!"{spanText entry.body}\t{entry.condition.label}\t" ++
  s!"{spanText s.tree}\t{spanText s.token}\t{s.op}\t" ++
  s!"{spanText a.n}\t{spanText a.limit}\t{spanText a.ty}\t" ++
  s!"{spanText a.left}\t{spanText a.right}\n"

def sites (file : FileMap) (baseEnv : Environment) (state : Elab.Frontend.State)
    (deps : Dependencies) : Option String := do
  let env := state.commandState.env
  let root <- definition? env `route ``UInt32
  let used := root.getUsedConstants
  guard (used.contains deps.left && used.contains deps.right)
  guard (used.all (fun c => baseEnv.contains c || c == deps.left || c == deps.right))
  let a <- atName file baseEnv env state.commands deps.left
  let b <- atName file baseEnv env state.commands deps.right
  let (initial, further) :=
    if a.site.decl.start < b.site.decl.start then (a, b) else (b, a)
  guard (initial.site.decl.stop <= further.site.decl.start)
  return initial.render ++ further.render

def asciiSource (bytes : ByteArray) : Bool :=
  bytes.size <= 8192 &&
  bytes.data.all (fun b => b == 9 || b == 10 || (32 <= b && b <= 126))

example : ([ByteArray.mk #[9, 10, 32, 126], ByteArray.mk #[0], ByteArray.mk #[13],
    ByteArray.mk #[127], ByteArray.mk #[255]].map asciiSource) =
    [true, false, false, false, false] := by decide +kernel

-- Only reviewed sources and the pinned Init import enter the frontend.
-- Compile the original separately at trust level zero before this step.
def locate (source path graph : String) : IO (Option String) := do
  let some deps := dependencies graph | return none
  let input := Parser.mkInputContext source path
  let (parsed, parser, log) <- Parser.parseHeader input
  unless log.toList.isEmpty do return none
  let header : Elab.HeaderSyntax := parsed
  unless !header.isModule && header.imports.all (fun i => i.module == `Init) do
    return none
  let opts := (({} : Options).setBool `Elab.async false).setBool `warningAsError true
  let (baseEnv, msgs) <- Elab.processHeader header opts log input (mainModule := `Range)
  unless msgs.toList.isEmpty do return none
  let state <- Elab.IO.processCommands input parser (Elab.Command.mkState baseEnv msgs opts)
  unless state.commandState.messages.toList.isEmpty do return none
  return sites input.fileMap baseEnv state deps

end Locate

-- Lean requires this initializer for the imported parser extensions.
-- It runs in the adapter process only, before the first import.
unsafe def main (args : List String) : IO UInt32 := do
  let [root, path, graphPath] := args | return 2
  try
    searchPathRef.set (<- getBuiltinSearchPath root)
    enableInitializersExecution
    let sourceBytes <- IO.FS.readBinFile path
    let graphBytes <- IO.FS.readBinFile graphPath
    unless Locate.asciiSource sourceBytes do return 7
    let some source := String.fromUTF8? sourceBytes | return 7
    let some graph := String.fromUTF8? graphBytes | return 7
    let result <- Locate.locate source path graph
    let some binding := result | return 7
    IO.print binding
    return 0
  catch e =>
    IO.eprintln e.toString
    return 2
