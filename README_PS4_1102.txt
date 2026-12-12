================================================================
PS4 11.02 — kbm_pc_raw.prx (PC 1:1 Mouse Translation + kbm_ps4 Override)
================================================================

1) تعطيل حركة الماوس في kbm_ps4:
   - مسار ملف kbm_ps4 المستهدف: /data/GoldHEN/kbm_ps4.ini
   - استبدل قسم [mouse] بما هو موجود في config/kbm_ps4_override.ini
     (mouse.enabled=0 و sensitivity=0.0) مع إبقاء الكيبورد مفعلاً.
   - إضافة kbm_pc_raw.prx أيضاً تحتوي على حماية override_kbm_ps4=1
     تقوم بتصفير جميع إطارات rightStick القادمة من kbm_ps4 قبل تطبيق حركة الماوس 1:1.

2) ترتيب التحميل في GoldHEN (/data/GoldHEN/plugins.ini):
   - ضع /data/GoldHEN/plugins/kbm_pc_raw.prx بعد kbm_ps4.prx مباشرة.

3) طريقتان لبناء ملف kbm_pc_raw.prx:
   أ) البناء السحابي التلقائي (بدون تثبيت أي أدوات):
      ارفع هذا المجلد إلى GitHub، وسيقوم ملف .github/workflows/build-prx.yml
      ببناء kbm_pc_raw.prx تلقائياً في ثوانٍ لتقوم بتنزيله من تبويب Actions!
   ب) البناء المحلي:
      $ export OO_PS4_TOOLCHAIN=/path/to/OpenOrbis/PS4Toolchain
      $ export GOLDHEN_SDK_PATH=/path/to/GoldHEN_Plugins_SDK
      $ make

4) النقل التلقائي إلى السوني (GoldHEN FTP على 192.168.1.50:2121):
   - ويندوز (PowerShell): .\scripts\deploy_ps4_ftp.ps1
   - لينكس / ماك: bash ./scripts/deploy_ps4_ftp.sh 192.168.1.50

5) التحكم أثناء اللعب:
   - Ctrl + PageUp   : زيادة الحساسية (+0.10x)
   - Ctrl + PageDown : خفض الحساسية (-0.10x)
   - زر الماوس الأيمن (ADS): مضاعف حساسية التصويب = 0.75x
