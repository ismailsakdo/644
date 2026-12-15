# SQL Server to Google Looker Studio — Complete Setup Notes

This guide documents the end-to-end pipeline for fetching MySQL data (`telemetry` table) from `air.usmtech.my` into Google Sheets and visualizing it in **Google Looker Studio** (formerly Google Data Studio).

---

## 1. Server Endpoint (`dashboard-data.php`)

Save this file in the **same folder** as `db.php` on your server (`https://air.usmtech.my/dashboard-data.php`).

```php
<?php
header('Content-Type: application/json; charset=utf-8');

$expected_token = 'age644';
$provided_token = $_GET['token'] ?? '';

if (!hash_equals($expected_token, $provided_token)) {
    http_response_code(401);
    echo json_encode(['status' => 'error', 'message' => 'Unauthorized']);
    exit;
}

try {
    require_once __DIR__ . '/db.php';

    if (!isset($conn) || !($conn instanceof mysqli)) {
        throw new Exception('Database connection unavailable');
    }

    $conn->set_charset('utf8mb4');

    // Query your telemetry table (adjust columns or LIMIT as needed)
    $sql = "SELECT * FROM telemetry LIMIT 1000";
    $result = $conn->query($sql);

    if (!$result) {
        throw new Exception('Query failed');
    }

    $rows = [];
    while ($row = $result->fetch_assoc()) {
        $rows[] = $row;
    }

    $result->free();
    $conn->close();

    echo json_encode([
        'status' => 'ok',
        'count' => count($rows),
        'data' => $rows
    ], JSON_UNESCAPED_UNICODE);
} catch (Throwable $e) {
    http_response_code(500);
    echo json_encode([
        'status' => 'error',
        'message' => $e->getMessage()
    ], JSON_UNESCAPED_UNICODE);
}
```

### Verification
- Open `https://air.usmtech.my/dashboard-data.php?token=age644` in your browser.
- Confirm it returns `{"status":"ok","count":...,"data":[...]}`.

---

## 2. Google Sheets Sync Script (`Code.gs`)

1. Open your **Google Sheet**.
2. Go to **Extensions → Apps Script**.
3. Replace the default code in `Code.gs` with the script below and click **Save**.

```javascript
const API_BASE_URL = 'https://air.usmtech.my/dashboard-data.php';
const API_TOKEN = 'age644';
const TARGET_SHEET_NAME = 'RawData';

function fetchDashboardData() {
  const endpoint = API_BASE_URL + '?token=' + encodeURIComponent(API_TOKEN);
  const response = UrlFetchApp.fetch(endpoint, { muteHttpExceptions: true });
  const statusCode = response.getResponseCode();
  const bodyText = response.getContentText();

  if (statusCode !== 200) {
    throw new Error('Request failed with HTTP ' + statusCode + ': ' + bodyText);
  }

  let payload;
  try {
    payload = JSON.parse(bodyText);
  } catch (err) {
    throw new Error('Invalid JSON response: ' + bodyText.slice(0, 300));
  }

  if (payload.status !== 'ok') {
    throw new Error('API error: ' + (payload.message || 'Unknown error'));
  }

  const rows = Array.isArray(payload.data) ? payload.data : [];
  const ss = SpreadsheetApp.getActiveSpreadsheet();
  const sheet = ss.getSheetByName(TARGET_SHEET_NAME) || ss.insertSheet(TARGET_SHEET_NAME);

  sheet.clearContents();

  if (rows.length === 0) {
    sheet.getRange(1, 1, 1, 2).setValues([['status', 'message']]);
    sheet.getRange(2, 1, 1, 2).setValues([['empty', 'No rows returned']]);
    return;
  }

  const headers = Object.keys(rows[0]);
  const matrix = rows.map(record =>
    headers.map(col => {
      const val = record[col];
      return val === null || val === undefined ? '' : val;
    })
  );

  sheet.getRange(1, 1, 1, headers.length).setValues([headers]);
  sheet.getRange(2, 1, matrix.length, headers.length).setValues(matrix);
  sheet.getRange(1, 1, 1, headers.length).setFontWeight('bold');
}
```

### Set Automatic Refresh Trigger
1. In the Apps Script editor, click **Triggers** (the clock icon on the left sidebar).
2. Click **+ Add Trigger** (bottom right).
3. Configure:
   - **Choose which function to run:** `fetchDashboardData`
   - **Select event source:** `Time-driven`
   - **Select type of time based trigger:** `Minutes timer` or `Hour timer` (e.g., every 15 minutes or every hour)
4. Click **Save** and authorize permissions when prompted.

---

## 3. Connect Google Sheets to Google Looker Studio (Google Data Studio)

Once `RawData` is populated in your Google Sheet, follow these steps to bring it into **Google Looker Studio**:

1. **Open Looker Studio:** Go to [lookerstudio.google.com](https://lookerstudio.google.com/) and sign in with the same Google account that owns the Google Sheet.
2. **Create a Blank Report:** Click **Blank Report** (or **Create → Report**).
3. **Select the Google Sheets Connector:**
   - In the *Add data to report* panel, choose **Google Sheets**.
   - Authorize Looker Studio if prompted.
4. **Pick Your Spreadsheet and Worksheet:**
   - Under **Spreadsheet**, select your Google Sheet name.
   - Under **Worksheet**, select **`RawData`**.
   - Keep **Use first row as headers** checked.
   - Click **Add** (bottom right), then **Add to Report**.
5. **Verify Field Types:**
   - In the right-hand **Data** panel, check that numeric columns show as `Number` (`123`) and timestamps/dates show as `Date` or `Date & Time`.
   - If a date or number is detected as `Text`, click the data type icon next to the field name and switch it to the proper format.
6. **Build Your Charts:**
   - Drag fields onto the default table or click **Add a chart** (Scorecard, Time series, Bar chart, Gauge) to visualize your `telemetry` metrics.

### Data Refresh Behavior in Looker Studio
- Looker Studio caches Google Sheets data for ~15 minutes by default.

- Link: https://docs.google.com/spreadsheets/d/1pfQossXDCfPDJfw4K1PSBtLs86Fvk9E4E_YFsVQHNbk/edit?usp=sharing
- To see the latest rows immediately after Apps Script updates `RawData`, click the **three-dot menu (`⋮`)** in the top-right of your Looker Studio report and select **Refresh data**.

---

## 4. Security Reminders
- **Rotate SQL password:** Change the database password in your hosting control panel and `db.php` since credentials were shared during setup.
- **Strengthen API token:** Replace `'age644'` with a longer random string (e.g., 24+ alphanumeric characters) in both `dashboard-data.php` and `Code.gs`.
