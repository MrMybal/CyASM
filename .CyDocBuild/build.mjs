import { readFile } from 'node:fs/promises';
import { resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { execFileSync } from 'node:child_process';

const here = fileURLToPath(new URL('.', import.meta.url));
const root = process.argv[2] ? resolve(process.argv[2]) : resolve(here, '../../CyDoc');
const pkg = JSON.parse(await readFile(resolve(root, 'package.json'), 'utf8'));
if (pkg.name !== 'cydoc' || pkg.version !== '0.2.0' ||
    pkg.repository?.url !== 'git+https://github.com/MrMybal/CyDoc.git') {
  throw new Error('Expected the CyDoc 0.2.0 reader from MrMybal/CyDoc.');
}
for (const command of ['build', 'check']) {
  execFileSync(process.execPath, [resolve(root, pkg.bin.cydoc), command, 'cydoc.config.json'],
    { cwd: here, stdio: 'inherit' });
}
console.log('CyDoc ' + pkg.version + ' · ' + pathToFileURL(resolve(here, '../Documentation/Documentation.html')));
