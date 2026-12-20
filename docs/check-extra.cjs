module.exports = async function linkExtraChecks({ page, targetUrl, assert }) {
  await page.goto(targetUrl + '#start-de');
  await page.waitForFunction(() => window.SCManual.getState().active?.id === 'start' && window.SCManual.getState().lang === 'de');
  assert.match(await page.locator('article').innerText(), /keinen Keygen/);
  for (const lang of ['de', 'en']) {
    if (lang === 'en') await page.click('[data-action="lang"][data-lang="en"]');
    assert.match(await page.locator('article').innerText(), /Copy session key.*Paste session key/s);
    await page.waitForFunction(() => {
      const steps = [...document.querySelectorAll('[data-link-zone]')];
      return steps.length === 5 && steps.every(box => {
        const bounds = box.getBoundingClientRect();
        const mark = box.querySelector('span').getBoundingClientRect();
        return box.querySelector('img').naturalWidth && mark.width > 0 && mark.height > 0 &&
          mark.left >= bounds.left && mark.right <= bounds.right &&
          mark.top >= bounds.top && mark.bottom <= bounds.bottom;
      });
    });
  }

  // Check legacy #lan-de deep-link switches to German
  await page.goto(targetUrl + '#lan-de');
  await page.waitForFunction(() => window.SCManual.getState().active?.id === 'lan' && window.SCManual.getState().lang === 'de');
  assert.match(await page.locator('article').innerText(), /Verbindung herstellen/);

  await page.click('article details:has(a[href="#poly-de"]) > summary');
  await page.click('article a[href="#poly-de"]');
  await page.waitForFunction(() => window.SCManual.getState().active?.id === 'poly' && window.SCManual.getState().lang === 'de');

  // Switch back to EN on #poly
  await page.locator('[data-action="lang"][data-lang="en"]').click();
  assert.match(await page.locator('article').innerText(), /Build a modulation cable/);
};
