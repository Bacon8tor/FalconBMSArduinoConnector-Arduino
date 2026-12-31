// Shows the page at http://localhost:8080 for testing:  node serve.mjs
import http from 'node:http';
import fs from 'node:fs/promises';
import path from 'node:path';
import {fileURLToPath} from 'node:url';

const root = path.dirname(fileURLToPath(import.meta.url));
const TYPES = {'.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.json': 'application/json', '.bin': 'application/octet-stream'};
http.createServer(async (req, res) => {
  try {
    const file = path.join(root, decodeURIComponent(new URL(req.url, 'http://x').pathname).replace(/\/$/, '/index.html'));
    if (!file.startsWith(root + path.sep) || !TYPES[path.extname(file)]) throw 0;
    const data = await fs.readFile(file);
    res.writeHead(200, {'Content-Type': TYPES[path.extname(file)], 'Cache-Control': 'no-cache'}).end(data);
  } catch { res.writeHead(404).end('Not found'); }
}).listen(8080, '127.0.0.1', () => console.log('Open http://localhost:8080 in Chrome or Edge'));
