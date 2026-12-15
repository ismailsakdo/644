# ThingSpeak to Google Sheets (Automated Append-Only Import)

This Google Apps Script fetches new data from a ThingSpeak channel and appends each new entry as a new row in Google Sheets without overwriting existing records or creating duplicates.

---

## 1. Google Apps Script (`Code.gs`)

Copy the entire code block below into your Google Apps Script editor (**Extensions > Apps Script**):

```javascript
/**
 * Imports new feed entries from ThingSpeak into Google Sheets.
 * Tracks the last imported Entry ID so existing rows are preserved
 * and only new rows are appended.
 */

const CONFIG = {
  CHANNEL_ID: 'YOUR_CHANNEL_ID',       // Replace with your numeric ThingSpeak Channel ID
  READ_API_KEY: 'YOUR_READ_API_KEY',   // Replace with your Read API Key (or leave '' if public)
  RESULTS_COUNT: 100,                  // Number of entries to check per run (max 8000)
  SHEET_NAME: 'ThingSpeakData'         // Target sheet tab name
};

function importThingSpeakData() {
  if (!CONFIG.CHANNEL_ID || CONFIG.CHANNEL_ID === 'YOUR_CHANNEL_ID') {
    throw new Error('Missing CHANNEL_ID. Update CONFIG.CHANNEL_ID before running.');
  }

  const lock = LockService.getScriptLock();
  if (!lock.tryLock(10000)) {
    Logger.log('Another instance is already running. Skipping this execution.');
    return;
  }

  try {
    const props = PropertiesService.getScriptProperties();
    const lastEntryId = parseInt(props.getProperty('LAST_ENTRY_ID') || '0', 10);

    // Build ThingSpeak Feeds API URL (always fetch latest entries, then filter by entry_id)
    let url = 'https://api.thingspeak.com/channels/' +
      encodeURIComponent(CONFIG.CHANNEL_ID) +
      '/feeds.json?results=' + encodeURIComponent(CONFIG.RESULTS_COUNT);

    if (CONFIG.READ_API_KEY && CONFIG.READ_API_KEY !== 'YOUR_READ_API_KEY') {
      url += '&api_key=' + encodeURIComponent(CONFIG.READ_API_KEY);
    }

    const response = UrlFetchApp.fetch(url, { muteHttpExceptions: true });
    const statusCode = response.getResponseCode();

    if (statusCode !== 200) {
      throw new Error('ThingSpeak API error (HTTP ' + statusCode + '): ' + response.getContentText());
    }

    const data = JSON.parse(response.getContentText());
    const channel = data.channel || {};
    const allFeeds = data.feeds || [];

    // Filter strictly for entries newer than LAST_ENTRY_ID and sort ascending
    const newFeeds = allFeeds
      .filter(function(feed) {
        return Number(feed.entry_id) > lastEntryId;
      })
      .sort(function(a, b) {
        return Number(a.entry_id) - Number(b.entry_id);
      });

    const ss = SpreadsheetApp.getActiveSpreadsheet();
    let sheet = ss.getSheetByName(CONFIG.SHEET_NAME);
    if (!sheet) {
      sheet = ss.insertSheet(CONFIG.SHEET_NAME);
    }

    // Add headers if the sheet is completely empty
    if (sheet.getLastRow() === 0) {
      const headers = [
        'Timestamp (UTC)',
        'Entry ID',
        channel.field1 || 'Field 1',
        channel.field2 || 'Field 2',
        channel.field3 || 'Field 3',
        channel.field4 || 'Field 4',
        channel.field5 || 'Field 5',
        channel.field6 || 'Field 6',
        channel.field7 || 'Field 7',
        channel.field8 || 'Field 8'
      ];
      sheet.getRange(1, 1, 1, headers.length).setValues([headers]);
    }

    if (newFeeds.length === 0) {
      Logger.log('No new entries to import.');
      return;
    }

    const rows = newFeeds.map(function(feed) {
      return [
        feed.created_at || '',
        feed.entry_id || '',
        feed.field1 !== null && feed.field1 !== undefined ? feed.field1 : '',
        feed.field2 !== null && feed.field2 !== undefined ? feed.field2 : '',
        feed.field3 !== null && feed.field3 !== undefined ? feed.field3 : '',
        feed.field4 !== null && feed.field4 !== undefined ? feed.field4 : '',
        feed.field5 !== null && feed.field5 !== undefined ? feed.field5 : '',
        feed.field6 !== null && feed.field6 !== undefined ? feed.field6 : '',
        feed.field7 !== null && feed.field7 !== undefined ? feed.field7 : '',
        feed.field8 !== null && feed.field8 !== undefined ? feed.field8 : ''
      ];
    });

    const startRow = sheet.getLastRow() + 1;
    sheet.getRange(startRow, 1, rows.length, rows[0].length).setValues(rows);

    const latestId = Number(newFeeds[newFeeds.length - 1].entry_id);
    if (latestId > lastEntryId) {
      props.setProperty('LAST_ENTRY_ID', String(latestId));
    }

    Logger.log('Imported ' + rows.length + ' new row(s). Latest Entry ID: ' + latestId);
  } finally {
    lock.releaseLock();
  }
}

/**
 * Run this once manually ONLY if you clear the sheet and want to re-import from scratch.
 */
function resetImportCursor() {
  PropertiesService.getScriptProperties().deleteProperty('LAST_ENTRY_ID');
  Logger.log('Import cursor reset. Next run will import available entries from the beginning.');
}
```

---

## 2. Setup Instructions for Students

### Step 1: Get Your ThingSpeak Keys
1. Log in to [ThingSpeak](https://thingspeak.com/).
2. Go to **Channels > My Channels** and select your channel.
3. Copy your **Channel ID** (shown at the top of the channel page).
4. Click the **API Keys** tab and copy your **Read API Key** *(do not use the Write API Key)*. If your channel is Public, you can leave `READ_API_KEY` empty (`''`).

### Step 2: Add the Script to Google Sheets
1. Create or open a **Google Sheet**.
2. In the top menu, click **Extensions > Apps Script**.
3. Delete any existing code in `Code.gs` and paste the script from Section 1.
4. Update `CHANNEL_ID` and `READ_API_KEY` inside `CONFIG`.
5. Click the **Save** icon (or press `Ctrl + S` / `Cmd + S`).

### Step 3: Authorize and Test Manually
1. Select `importThingSpeakData` from the function dropdown in the toolbar and click **Run**.
2. When prompted for permissions, click **Review permissions > Choose your Google account > Advanced > Go to [Project Name] (unsafe) > Allow**.
3. Check your Google Sheet—a new tab named `ThingSpeakData` should appear with your headers and data rows.

### Step 4: Automate with a Time-Driven Trigger
1. In the Apps Script editor, click **Triggers** (the clock icon on the left sidebar).
2. Click **+ Add Trigger** (bottom right).
3. Configure the trigger settings:
   - **Choose which function to run:** `importThingSpeakData`
   - **Choose which deployment should run:** `Head`
   - **Select event source:** `Time-driven`
   - **Select type of time based trigger:** `Minutes timer`
   - **Select minute interval:** `Every 5 minutes` *(recommended)* or `Every minute`
4. Click **Save**.

---

## 3. Important Notes & Troubleshooting

* **Appends New Rows (No Overwriting):** The script remembers the last `Entry ID` it imported. Each run adds only new rows to the bottom of the sheet.
* **1-Minute vs. 5-Minute Triggers:** Free `@gmail.com` accounts have a **90-minute daily total trigger runtime limit**. Running every 5 minutes keeps you safely under the limit 24/7. If you choose `Every minute`, monitor **Executions** in Apps Script to ensure you do not hit the daily quota.
* **Write API Key vs. Read API Key:** A **Write API Key** only sends data *to* ThingSpeak (e.g., from an ESP32 or Arduino). Google Sheets needs the **Read API Key** to pull data *from* ThingSpeak.
* **Re-importing After Clearing Data:** If you delete rows in your sheet and want to fetch them again, run `resetImportCursor` once from the Apps Script toolbar before running `importThingSpeakData`.
