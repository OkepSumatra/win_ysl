package io.github.okepsumatra.winysl;

import android.content.Context;
import android.content.res.ColorStateList;
import android.content.res.Configuration;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.LinearLayout;
import android.widget.TextView;

/** Warna dan bentuk yang dipakai tampilannya, terang atau gelap mengikuti HP. */
final class Rupa {
    final Context c; final int kartu, teks, redup, aksen, isiAksen, abu, hijau, kuning, merah; private final float rapat;

    Rupa(Context c) {
        this.c = c; rapat = c.getResources().getDisplayMetrics().density; boolean g = (c.getResources().getConfiguration().uiMode & Configuration.UI_MODE_NIGHT_MASK) == Configuration.UI_MODE_NIGHT_YES;
        kartu = g ? 0xFF1D1F24 : 0xFFFFFFFF; teks = g ? 0xFFECEDEF : 0xFF1B1D22; redup = g ? 0xFFA9B0BC : 0xFF565D69; aksen = g ? 0xFF5CB2FF : 0xFF005FB8; isiAksen = g ? 0xFF06223C : 0xFFFFFFFF; abu = g ? 0xFF2C2F36 : 0xFFE9EBEF; hijau = g ? 0xFF6CCB7F : 0xFF1A7F37; kuning = g ? 0xFFE3B341 : 0xFF9A6700; merah = g ? 0xFFFF8F87 : 0xFFB42318;
    }

    int dp(float n) { return Math.round(n * rapat); }
    GradientDrawable kotak(int warna, float r) { GradientDrawable d = new GradientDrawable(); d.setColor(warna); d.setCornerRadius(dp(r)); return d; }

    TextView tulisan(float ukuran, int warna, boolean tebal) { TextView t = new TextView(c); t.setTextSize(ukuran); t.setTextColor(warna); t.setLineSpacing(0, 1.15f); if (tebal) t.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL)); return t; }

    Button tombol(boolean utama, View.OnClickListener k) {
        Button b = new Button(c); b.setAllCaps(false); b.setTextSize(15); b.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL)); b.setStateListAnimator(null); b.setMinHeight(dp(48)); b.setMinimumHeight(dp(48)); b.setMinWidth(0); b.setMinimumWidth(0); b.setPadding(dp(18), dp(10), dp(18), dp(10)); int depan = utama ? isiAksen : aksen;
        b.setTextColor(new ColorStateList(new int[][] {{-android.R.attr.state_enabled}, {}}, new int[] {redup, depan})); GradientDrawable d = new GradientDrawable(); d.setCornerRadius(dp(10)); d.setColor(new ColorStateList(new int[][] {{-android.R.attr.state_enabled}, {}}, new int[] {abu, utama ? aksen : abu})); b.setBackground(new RippleDrawable(ColorStateList.valueOf(depan & 0x33FFFFFF), d, null)); b.setOnClickListener(k); return b;
    }

    CheckBox centang(String s, boolean ya) { CheckBox b = new CheckBox(c); b.setText(s); b.setTextSize(15); b.setTextColor(teks); b.setButtonTintList(ColorStateList.valueOf(aksen)); b.setMinHeight(dp(48)); b.setPadding(dp(6), 0, 0, 0); b.setChecked(ya); return b; }

    LinearLayout tegak() { LinearLayout l = new LinearLayout(c); l.setOrientation(LinearLayout.VERTICAL); return l; }
    LinearLayout kartu() { LinearLayout l = tegak(); l.setBackground(kotak(kartu, 16)); l.setPadding(dp(20), dp(18), dp(20), dp(20)); return l; }
    LinearLayout.LayoutParams lebar(float atas) { LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT); p.topMargin = dp(atas); return p; }
    View titik(int warna) { View v = new View(c); v.setBackground(kotak(warna, 5)); LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(dp(10), dp(10)); p.gravity = Gravity.TOP; p.topMargin = dp(6); p.setMarginEnd(dp(10)); v.setLayoutParams(p); return v; }
}
