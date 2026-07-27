#!/usr/bin/env bash
# 公司代理下 archive.ubuntu.com/noble 与 debuginfod 常 403/超时。
# 改为从 Launchpad 直接下载与当前库版本匹配的 .ddeb，再用 dpkg 安装。
set -euo pipefail

OUT_DIR="${TMPDIR:-/tmp}/dbgsym-debs"
mkdir -p "$OUT_DIR"
cd "$OUT_DIR"

need_ver_stdc="$(dpkg-query -W -f='${Version}' libstdc++6)"
need_ver_gcc="$(dpkg-query -W -f='${Version}' libgcc-s1)"
echo "==> installed libstdc++6=${need_ver_stdc}"
echo "==> installed libgcc-s1=${need_ver_gcc}"

URLS=(
  "https://launchpad.net/ubuntu/+archive/primary/+files/libstdc++6-dbgsym_${need_ver_stdc}_amd64.ddeb"
  "https://launchpad.net/ubuntu/+archive/primary/+files/libgcc-s1-dbgsym_${need_ver_gcc}_amd64.ddeb"
)

echo "==> Download .ddeb from Launchpad"
for url in "${URLS[@]}"; do
  fname="$(basename "$url")"
  echo "  get $fname"
  curl -fL --connect-timeout 20 --max-time 600 -o "$fname" "$url"
done

echo "==> Install with dpkg"
sudo dpkg -i libstdc++6-dbgsym_*.ddeb libgcc-s1-dbgsym_*.ddeb

# libc 调试符号一般在主仓库的 libc6-dbg（你已安装）
if ! dpkg -l libc6-dbg 2>/dev/null | grep -q '^ii'; then
  echo "==> Try install libc6-dbg (may fail if archive.ubuntu.com is blocked)"
  sudo apt-get install -y libc6-dbg || true
fi

echo "==> Done"
dpkg -l libc6-dbg libstdc++6-dbgsym libgcc-s1-dbgsym | awk 'NR==1 || /^ii|^un/'
