# Event scripts: research notes

Found with `--trace-call` (README) and `tools/evtscan.py` (reference walker; run it with the ROM next to the tool).

## Interpreter - verified

`05:C132` (X = script address, bank `$07`): it pushes the old state, sets the pointer `$28-$2A` = X / `$07`, and loops:
`$C733` reads one byte and `$C73C` reads a word.

- Opcodes `>= $60` show stage-dialogue string `op - $5F` (`05:BF93`: the string id comes from `05:C0FF`, the
  dialogue block from `$15FC`, loaded by `05:9E85`).
- `$5B-$5F` are one-byte no-ops.
- `$00-$5A` dispatch through the word table at `05:C16A`.
- `$00` ends the script (`INC $2B`).
- `$5A` ends it and sets bit 0 of `$2C`.
- `$01` is a relative jump.
- Conditional opcodes read their arguments, then a signed byte offset relative to the byte after it (`05:C748`), and
  jump when the condition holds.

Argument layout per opcode (`b` byte, `w` word, `r` branch offset; from the handlers, no handler reads script bytes in
callees): see `SPEC` in `tools/evtscan.py`. Walking every script from the entry tables below with this layout reaches
1663 + 50 scripts with no jump into the middle of an instruction, so the lengths are taken as verified. What each
condition tests is not decoded (examples: `$10` compares `$157C` with its byte argument).

## Entry tables (bank `$07`, 30 stages, index `$15FC`)

| Table | Contents | Used by |
|---|---|---|
| `07:84AE` | per stage: list of script pointers, one per town (lengths = the town counts of the `cities` table) | `05:B820` (Y = town) |
| `07:87FA` | per stage: second list of script pointers | `05:B860` (Y = `$26`) |
| `07:8782` | per stage: one script | `05:B889` |
| `07:87BE` | per stage: one script | `05:B8AE` |
| `07:B950` | 22 scripts (index from `05:B932`), at `$B97C-$BD43` | `05:B8D6` |

The scripts of the first four tables occupy `$88E4-$B94F` (5 bytes unused). The first stage's opening dialogue is the
`07:8782` script of stage 0 (`$88E4`), which shows strings 1-4 of dialogue block 117.

## Next steps (for a mod format)

Export all scripts of `$88E4-$B94F` and `$B97C-$BD43` as one labelled listing per region. Reassembling it into the same
region and rewriting the pointer tables from labels lets scripts grow as long as the region total fits. Name opcodes
as their meaning is verified.
