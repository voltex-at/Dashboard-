#!/usr/bin/env bash
# Run once on YOUR trusted computer, from a clone of voltex-at/Dashboard-.
# The CLI encrypts GitHub environment secrets locally; no private key enters git.
set -euo pipefail
set +x
umask 077
REPO=voltex-at/Dashboard-
ENV=stable-release
[[ $# == 2 ]] || { echo "Usage: $0 /path/to/approved-root-ca-bundle.pem /secure/private/key-directory" >&2; exit 2; }
CA="$(realpath "$1")"
mkdir -p "$2"
KEYDIR="$(realpath "$2")"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
case "$KEYDIR/" in "$ROOT/"*) echo "Key directory must be outside the repository." >&2;exit 2;; esac
KEY="$KEYDIR/dashboardy-signing.pem"
PUB="$KEYDIR/dashboardy-public.pem"
[[ -s "$CA" && $(wc -c < "$CA") -le 48000 ]] || { echo "Provide an approved, non-empty CA bundle <= 48 KB." >&2; exit 2; }
if grep -q 'PRIVATE KEY' "$CA"; then echo "CA bundle contains a private key!" >&2;exit 2;fi
openssl crl2pkcs7 -nocrl -certfile "$CA" -out /dev/null
gh auth status --hostname github.com >/dev/null 2>&1 || { echo "Authenticate GitHub CLI on this computer first: gh auth login";exit 2; }
# Do not create/reconfigure an environment silently. Owner must review protection rules.
rules="$(gh api "repos/$REPO/environments/$ENV" --jq '.protection_rules | length')"
[[ "$rules" =~ ^[0-9]+$ && "$rules" -ge 1 ]] || { echo "Configure and protect stable-release in GitHub Settings → Environments before provisioning.";exit 2; }
existing="$(gh secret list --repo "$REPO" --env "$ENV" --json name --jq '.[].name')"
if grep -Eq '^DASHBOARDY_(SIGNING_KEY|ROOT_CA_BUNDLE)$' <<<"$existing"; then
  echo "OTA secret already present. Refusing to overwrite or rotate a key. Inspect the environment before proceeding.";exit 2
fi
[[ ! -e "$KEY" && ! -e "$PUB" ]] || { echo "Existing local key: refuse to overwrite; preserve the key and resume provisioning manually.";exit 2; }
printf 'Generate and upload a NEW release signing key to %s/%s? Type PROVISION: ' "$REPO" "$ENV"
read -r yes
[[ "$yes" == PROVISION ]] || exit 1
chmod 700 "$KEYDIR"
openssl ecparam -name prime256v1 -genkey -noout -out "$KEY"
chmod 600 "$KEY"
openssl ec -in "$KEY" -pubout -out "$PUB" 2>/dev/null
gh secret set DASHBOARDY_SIGNING_KEY --repo "$REPO" --env "$ENV" < "$KEY"
gh secret set DASHBOARDY_ROOT_CA_BUNDLE --repo "$REPO" --env "$ENV" < "$CA"
actual="$(gh secret list --repo "$REPO" --env "$ENV" --json name --jq '.[].name')"
grep -qx 'DASHBOARDY_SIGNING_KEY' <<<"$actual"
grep -qx 'DASHBOARDY_ROOT_CA_BUNDLE' <<<"$actual"
echo "Both secret names verified; private key remains in $KEYDIR. Back it up securely. Do not upload/share the private key."
openssl pkey -pubin -in "$PUB" -outform DER | openssl dgst -sha256
echo "Now run the Signed Dashboardy candidate workflow with publish_release=false; USB-flash only after hardware acceptance."
