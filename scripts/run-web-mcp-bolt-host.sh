#!/bin/sh
# REA MCP over stdio for the analysis host, restricted to the tool families this
# host can serve. Lives at its installed path: the plugin definition on the Mac
# runs it over ssh.
set -eu
/usr/bin/mountpoint -q /mnt/data
exec /usr/bin/docker run --rm -i --pull=never --label rea.client=dsh-web --network=none --read-only \
  --cap-drop=ALL --security-opt=no-new-privileges --user 1000:1000 --pids-limit=96 --memory=6g \
  --env TMPDIR=/output --env REA_JADX_HEAP_MIB=4096 \
  --env REA_MCP_TOOL_FAMILIES=direct,enhanced,firmware,session,artifact \
  --env REA_MCP_TOOL_CATALOG_PROFILE=full \
  --mount type=bind,src=/mnt/data/rea/input,dst=/input,readonly \
  --mount type=bind,src=/mnt/data/rea/output,dst=/output \
  sha256:26cf05b437aa530e6651504567fcbdd2fed8e7f14ccbe75f928e4e43891350c5 mcp
