# Vocal Words

פלאגין VST3 ל־Windows: מזהה את המילים ששרים בעברית, ושם אפקט רק על המילה שמסמנים.

## איך עובדים
1. שמים את Vocal Words על ערוץ השירה ב־Live, בתצוגת Arrangement.
2. לוחצים **הקלטת השירה** ואז Play. עוצרים בסוף הקטע.
3. בפעם הראשונה יורד מודל העברית (1.6 ג׳יגה). זה קורה פעם אחת, ומשם הזיהוי רץ על המחשב בלי אינטרנט.
4. לוחצים על מילה ובוחרים דיליי, ריוורב או סטאטר. Ctrl או Shift לבחירת כמה מילים.
5. לחיצה כפולה מתקנת כתיב. את קצות המילה הנבחרת גוררים על הסרט.
6. **מילות השיר**: מדביקים את הטקסט, והזיהוי רק מתאים אותו לזמנים.

# Karaoke Maker

פלאגין VST3 שמוריד את השירה משיר. גוררים קובץ, מחכים, וגוררים את הקריוקי לערוץ ב־Live.
**קריוקי מיידי** מחליש את השירה ישר במה שמתנגן בערוץ, בלי לחכות.

# Sheep Shears

פלאגין VST3 לניקוי שירה. מקליטים קטע, וכל ס׳, עיצור קשה ונשימה הופכים לכבשה על הגבעה.
גוררים כבשה למטה כדי להנמיך אותה, ורואים כמה צמר נגזז. אפשר גם ליישר פסגות, לשנות צליל, להזיז גובה או להחליף בצליל רך יותר מאותה הקלטה.

## רישוי
© Bareket Studio. הקוד ברישיון AGPL-3.0 (ראו LICENSE).
משתמש ב־[JUCE](https://juce.com) (AGPLv3), [whisper.cpp](https://github.com/ggml-org/whisper.cpp) (MIT),
מודל העברית של [ivrit.ai](https://huggingface.co/ivrit-ai/whisper-large-v3-turbo-ggml) (Apache-2.0),
מנוע ההפרדה [demucs.cpp](https://github.com/sevagh/demucs.cpp) (MIT, שונה לטובת מהירות) עם מודל [Demucs](https://github.com/facebookresearch/demucs) (MIT) ו־[Eigen](https://eigen.tuxfamily.org) (MPL2),
והגופנים Karantina, IBM Plex Sans Hebrew ו־Secular One (OFL).
