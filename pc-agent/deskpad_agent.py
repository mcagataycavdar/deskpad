"""
DeskPad ajanı - konsol sürümü (hata ayıklamak için).
Günlük kullanım için DeskPad.pyw'yi (tepsi uygulaması) çalıştır.

Çalıştır: python deskpad_agent.py            (port otomatik bulunur)
          python deskpad_agent.py --port COM5
"""
import argparse
import time

from media import HAVE_NOW_PLAYING
from service import AgentService


def main():
    ap = argparse.ArgumentParser(description="DeskPad Windows ajanı")
    ap.add_argument("--port", help="Örn. COM5 (boş bırakılırsa CH343 otomatik bulunur)")
    args = ap.parse_args()

    if not HAVE_NOW_PLAYING:
        print("Not: çalan parça bilgisi kapalı (winrt paketleri kurulu değil).")

    svc = AgentService(port=args.port)
    svc.start()
    try:
        while True:
            time.sleep(1)
    except KeyboardInterrupt:
        svc.stop()


if __name__ == "__main__":
    main()
