// Pollen manual: the built HTML to PDF with Playwright's Chromium (make manual-pdf).
//   node tools/manual/pdf.js build/manual
// Writes Pollen-manual.pdf (A5) and Pollen-quick-reference.pdf (A4 landscape, two sides).
const path = require('path');
const { chromium } = require('playwright');
(async () => {
  const dir = path.resolve(process.argv[2] || 'build/manual');
  const browser = await chromium.launch();
  const page = await browser.newPage();
  for (const [name, opts] of [['Pollen-manual', { format: 'A5' }],
                              ['Pollen-quick-reference', { width: '297mm', height: '210mm' }]]) {
    await page.goto('file://' + path.join(dir, name + '.html'), { waitUntil: 'networkidle' });
    await page.pdf({ path: path.join(dir, name + '.pdf'), printBackground: true, preferCSSPageSize: true, ...opts });
    console.log('manual: ' + path.join(dir, name + '.pdf'));
  }
  await browser.close();
})();
