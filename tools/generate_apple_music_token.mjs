#!/usr/bin/env node
import { readFileSync, writeFileSync } from 'node:fs';
import { createPrivateKey, sign } from 'node:crypto';

const [keyPath, teamId, keyId, outputPath] = process.argv.slice(2);
if (!keyPath || !teamId || !keyId || !outputPath) {
  console.error('Usage: node tools/generate_apple_music_token.mjs PRIVATE_KEY TEAM_ID KEY_ID OUTPUT_JSON');
  process.exit(2);
}

const key = createPrivateKey(readFileSync(keyPath));
if (key.asymmetricKeyType !== 'ec' || key.asymmetricKeyDetails?.namedCurve !== 'prime256v1') {
  throw new Error('MusicKit requires a P-256 EC private key');
}
const base64url = value => Buffer.from(JSON.stringify(value)).toString('base64url');
const now = Math.floor(Date.now() / 1000);
const expires = now + 30 * 24 * 60 * 60;
const input = `${base64url({ alg: 'ES256', kid: keyId, typ: 'JWT' })}.${base64url({ iss: teamId, iat: now, exp: expires })}`;
const signature = sign('sha256', Buffer.from(input), { key, dsaEncoding: 'ieee-p1363' });
const developerToken = `${input}.${signature.toString('base64url')}`;
writeFileSync(outputPath, `${JSON.stringify({ developerToken, expires }, null, 2)}\n`, { mode: 0o600 });
console.log(`Wrote Apple Music developer token, expires ${new Date(expires * 1000).toISOString()}`);
