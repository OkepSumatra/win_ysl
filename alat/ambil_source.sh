set -e
cd ~
[ -d edk2-msm ] || git clone -q https://github.com/ishakumari5/edk2-msm.git
cd edk2-msm
git submodule init
git config submodule.Common/edk2.url https://github.com/ishakumari5/edk2.git
sub() {
  local log=/tmp/sub-$(echo "$2" | tr / _).log t
  for t in 1 2 3; do
    if git submodule update --init --depth 1 "$2" >"$log" 2>&1; then echo "ok $2"; return 0; fi
    sleep 2
  done
  echo "GAGAL $2: $(tail -1 "$log")"
}
paths() { git config -f .gitmodules --get-regexp 'path$' | awk '{print $2}'; }
# git locks .git/config during submodule init, so fetch one at a time per repo
for p in $(paths | grep -v Installer); do sub . "$p"; done
SI=$(paths | grep SimpleInit)
( cd Common/edk2; for p in $(paths | grep -viE 'openssl|cmocka|googletest|jansson|mbedtls|spdm|subhook'); do sub . "$p"; done ) &
( cd "$SI"; for p in $(paths); do sub . "$p"; done ) &
wait
git submodule status
du -sh .
