/* Run once per path in the pinned base listing. */
#include "m5/coverage.h"

static M5Status inspect(char **argv, Report *out) {
  CommitId base, blob;
  unsigned id, rank;
  StoreHash hash;
  SiteCounts counts;
  char *fields[1];
  M1Bytes src;
  M5Status rc;
  if (!number(argv[1], &id) || !id || !object_id(&base, argv[2]) ||
      !number(argv[3], &rank) || !rank || !object_id(&blob, argv[4]) ||
      strlen(argv[5]) >= M3_PATH || !m3_path(argv[5])) return M5_BAD;
  rc = receive(fields, 1);
  if (rc != M5_OK) return rc;
  src.data = (const unsigned char *)fields[0];
  src.len = strlen(fields[0]);
  if (!digest(src.data, src.len, &hash)) return M5_TOOL;
  rc = count_sites(src, argv[5], &counts);
  if (rc != M5_OK) return rc;
  return append_line(out, "%u\t%s\t%u\t%s\t%s\t%s\t%zu\t%s\t%u\t%u\t%u\t%u\t%u\t%u\n",
    id, base.oid, rank, blob.oid, argv[5], hash.tag, src.len, m3_status(counts.parse),
    counts.comparisons, counts.functions, counts.admitted, counts.outside,
    counts.unsupported, counts.limited);
}

int main(int argc, char **argv) {
  static Report out;
  return deliver(argc == 6 ? inspect(argv, &out) : M5_BAD, &out);
}
