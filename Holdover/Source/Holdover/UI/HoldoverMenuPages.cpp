#include "UI/HoldoverMenuPages.h"

namespace HoldoverMenu
{
	static TArray<FPage>& Registry()
	{
		static TArray<FPage> Pages;
		return Pages;
	}

	void RegisterPage(FPage Page)
	{
		TArray<FPage>& Pages = Registry();
		Pages.RemoveAll([&Page](const FPage& P) { return P.Id == Page.Id; });
		Pages.Add(MoveTemp(Page));
		Pages.StableSort([](const FPage& A, const FPage& B) { return A.Order < B.Order; });
	}

	const TArray<FPage>& GetPages()
	{
		return Registry();
	}
}
