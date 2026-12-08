# P4 Launcher – Irina Uchitel

גרסה של P4 Launcher ללוח **Guition ESP32-P4 4.3" (JC4880P443C, שבב v3)**, מבוססת על 0.33.0 של
[abedchina/esp32-p4-launcher-v3-fix](https://github.com/abedchina/esp32-p4-launcher-v3-fix) (שמבוסס על giltal/ESP32_P4_Launcher).

## מה שונה מהמקור
- השם במסך הבית: **Irina Uchitel** (במקום Abed Mihilia).
- עדכוני הלאנצ'ר (Settings → Update) מגיעים מה-repo הזה:
  `https://raw.githubusercontent.com/irinauchitel-eng/p4-launcher/main/latest.json`
- רשימת האפליקציות של ה-Store נלקחת מהקובץ `apps.json` שב-repo הזה (האפליקציות עצמן עדיין מאוחסנות אצל abedchina).
- מספר גרסה: 0.33.4 (קוד זהה ל-0.33.0, רק השינויים שלמעלה).
- רקע פרחים: מובנה בקושחה (נכתב לכרטיס כ-`launcher/bg_irina_1.png`).

## התקנה
**דרך א' – בלי צריבה (הלוח כבר מריץ Launcher 0.33):**
1. מעתיקים את תוכן התיקייה `SDcard` לשורש כרטיס ה-SD (הקבצים `launcher/background.png`, `update/ota_url.txt`, `update/apps_url.txt`).
2. מחזירים את הכרטיס ללוח, מתחברים ל-Wi-Fi ובוחרים Settings → Update. הלאנצ'ר יוריד את 0.33.4 מה-repo הזה.

**דרך ב' – צריבה מלאה:**
צורבים את `firmware/launcher_guition_p4_43_v3_0.33.4_full.bin` בכתובת `0x0` עם esptool-js (Chrome/Edge) או:
```
esptool --chip esp32p4 write-flash 0x0 launcher_guition_p4_43_v3_0.33.4_full.bin
```

## קבצי השרת (ב-repo הזה)
- `latest.json` – מידע על הגרסה האחרונה (הלאנצ'ר בודק אותו ב-Settings → Update)
- `release/launcher_guition_p4_43_v3.bin` – קובץ העדכון
- `apps.json` – רשימת האפליקציות של ה-Store

לפרסום גרסה חדשה: מחליפים את `release/launcher_guition_p4_43_v3.bin`, ומעדכנים ב-`latest.json` את `version`, `size` ו-`sha256`.
